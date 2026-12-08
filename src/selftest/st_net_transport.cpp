// Stratosphere rebuild - self-tests for src/game/net_transport.cpp (I67 / M119).
//
// P119a/P119b/P119c STEP 1 verdicts, updated by 136c chunk 1 (session 363):
// 0x0040efa0 and 0x0040f260 ARE testable (RE_SELFTESTs at the 136c chunk 1
// block): the CS only faults when uninitialised (session-362
// InitializeCriticalSection recipe; a balanced Enter/Leave without contention
// leaves the CS bytes identical, the "OS heap pointers" claim was wrong), and
// 0x00414650 with a pinned-0 peerMask returns 1 without DP. The heap verdict
// stands (RE_SELFTEST_SKIP lines at the 136c chunk 1 block name each reason)
// for 0x0040f450, 0x0040f9d0 and 0x0040f9f0; the 0x0040f900/0x0040fbd0 "cannot
// be compared" verdict was REVERSED by 136d (session 367): only DERIVED values
// are st.ret'ed (fields read through the fresh pointer, NULL-ness, counts),
// never the fresh addresses themselves - the pattern of the 0x00415780
// Net_PoolAlloc16 gate below.
// P119d/P119e chunk (session 349): 0x0040fc00/0x0040fc80 became mock-vtable
// RE_SELFTESTs in 136c chunk 1 (session 363; the "0x0040fc00 additionally the
// CreateEventA path" note was wrong - the asm has no CreateEventA, only the
// CreateGroup CALL [ECX+0x14]). Still NOT TESTABLE:
//   0x0040fea0 - CreateEventA [0x0060057c] plus the tail CALL 0x005287c0
//     (_beginthread) starting worker 0x00413c20 on the fixture
//     (RE_SELFTEST_SKIP at the 136c chunk 2 block); its DP CreatePlayer
//     (CALL [EDX+0x18]) mocks fine - the 0x0040ffa0 gate shows that shape.
//   0x0040fcc0 - Open/GetCaps mock fine but the tail CALL 0x0040fea0 starts the
//     worker thread (RE_SELFTEST_SKIP in the 136c chunk 1 block).
// 136c chunk 2 (session 364) REVERSED the last two entries of the old list:
// 0x0040ffa0 is a mock-DP-vtable gate (DestroyPlayer [EDX+0x24] + Close
// [EAX+0x10] on the chunk-1 g_dpVtblFC pool - "needs a live DP session" was
// wrong), and 0x0040ffe0 is gated with the st_net_sync timeGetTime pin +
// mask-0-send recipe (flush callees on empty queues, stats/seqid/keep-alive
// arms - the full arm list is in the 0x0040ffe0 gate header).
#include <windows.h>              // CRITICAL_SECTION (SetLocalPlayerDPID mirror)
#include <stdint.h>
#include <stddef.h>
#include <string.h>               // memset (static-init CS in the mirror)
#include "../core/selftest.h"
#include "../data/globals.h"
#include "../game/net_transport.h" // H2 (session 185): CNetBandwidthStats + SCoalesceSendBuffer - definitions live there (header has no #defines)

// CNetBandwidthStats (0x84): ../game/net_transport.h (H2, session 185; one definition).

// CNetBandwidthStats_Clear (0x0040f990, thiscall ECX=self, bare RET): zeroes the
// 19 DWORDs +0x00..+0x48 and leaves +0x4c..+0x80 untouched.
// FAST PATH (Argon audit OK) + this gate.
RE_SELFTEST(0x0040f990, "CNetBandwidthStats_Clear", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CNetBandwidthStats *);
    CNetBandwidthStats *stats = (CNetBandwidthStats *)st.buf(0, sizeof(CNetBandwidthStats));
    st.fill(stats, sizeof(CNetBandwidthStats));
    st.call<T>(stats);
}

// CNetBandwidthStats_UpdateRollingAverage (0x004101f0, thiscall ECX=self,
// stack {now, intervalMs}, RET 8). FAST PATH (Argon audit OK) + this gate
// (P119e STEP 3). Covers: early exit now < +0x4c; window-expired reset
// (accumTime >= 1000); accumulating (1 <= accumTime+delta < 1000); the
// 19-counter zero pass +0x00..+0x48; window bookkeeping +0x4c/+0x50.
// Division by zero (accumTime + delta == 0) is avoided: the original's u32
// DIV at 0x0041022b would fault identically.
RE_SELFTEST(0x004101f0, "CNetBandwidthStats_UpdateRollingAverage", 300)
{
    typedef void (__attribute__((thiscall)) *UpdateRollingAverage_t)(CNetBandwidthStats *, uint32_t, uint32_t);

    CNetBandwidthStats *stats = (CNetBandwidthStats *)st.buf(0, sizeof(CNetBandwidthStats));
    st.fill(stats, sizeof(CNetBandwidthStats));

    uint32_t now = st.rand();
    uint32_t interval = st.range(1, 100);

    if (st.range(0, 4) == 0) {
        // Early-exit path: dwNowTick < dwNextUpdateTick
        stats->dwNextUpdateTick = now + st.range(1, 1000);
    } else {
        // Update path: dwNowTick >= dwNextUpdateTick
        stats->dwNextUpdateTick = now - st.range(0, 100);
        uint32_t delta = st.range(0, 500);
        stats->dwLastUpdateTick = now - delta;
        if (st.range(0, 1)) {
            // Window expired path: elapsedMs >= 1000
            stats->dwAccumTimeMs = st.range(1000, 5000);
        } else {
            // Accumulating path: 1 <= elapsedMs < 1000
            stats->dwAccumTimeMs = st.range(0, 999 - delta);
            if (stats->dwAccumTimeMs == 0 && delta == 0) {
                stats->dwAccumTimeMs = 1;
            }
        }
    }

    st.call<UpdateRollingAverage_t>(stats, now, interval);
}

// P119h/P119i chunk (session 350) "NOT TESTABLE per STEP 1" - ALL FIVE
// REVERSED by 136c chunk 2 (session 364) with RE_SELFTESTs at the chunk-2
// block: 0x00410290 (the 8-byte iterator malloc/free is stack-local; st.ignore
// of the SmartHeap block 0x0056f920,0x400 plus a 150-case cap keeps the Q52
// margin), 0x004103e0 + 0x004104d0 (mock handler vtables; the 0x00415260 arms
// reuse the known-sender fixture of the existing 0x00415260 gate), 0x00410660
// (mock factory/dtor objects in file-scope statics) and 0x00410940 (the
// st_net_sync timeGetTime pin; per-node packet blocks keep refcount >= 2 so
// the 0x00410a20 free never runs here). 0x004107d0, 0x00410860, 0x00410a20
// keep their fast-path gates.

// ---- mirrors pinned to the file-local views in net_transport.cpp ----
struct CDynArraySt {            // containers.h CDynArray (0x18)
    void    *pData;             // +0x00
    int32_t  nCount;            // +0x04
    int32_t  nElemSize;         // +0x08
    int32_t  nCapacity;         // +0x0c
    int32_t  nGrowBy;           // +0x10
    int32_t  bZeroInit;         // +0x14
};
static_assert(sizeof(CDynArraySt) == 0x18, "CDynArraySt mirror size");

struct CFreeListPoolSt {        // containers.h CFreeListPool (0x0c)
    void      *pFreeHead;       // +0x00
    int32_t    nBlockCount;     // +0x04
    CDynArraySt *pBlockArray;   // +0x08
};
static_assert(sizeof(CFreeListPoolSt) == 0x0c, "CFreeListPoolSt mirror size");

struct SNetPacketHeapNodeSt {   // 0x10
    uint8_t             *pData; // +0x00
    uint32_t             nSize; // +0x04
    SNetPacketHeapNodeSt *pNext;// +0x08
    SNetPacketHeapNodeSt *pPrev;// +0x0c
};
static_assert(sizeof(SNetPacketHeapNodeSt) == 0x10, "SNetPacketHeapNodeSt mirror size");

struct SNetPacketHeaderSt {     // 0x04
    int16_t nSize;              // +0x00
    int16_t nRefCount;          // +0x02
};
static_assert(sizeof(SNetPacketHeaderSt) == 0x04, "SNetPacketHeaderSt mirror size");

struct CNetPacketHeapSt {       // 0x18 (transport +0x30c)
    uint8_t             *pRawBuffer;      // +0x00
    CFreeListPoolSt      freeListNodes;   // +0x04
    SNetPacketHeapNodeSt *pFreeBlocksHead;// +0x10
    SNetPacketHeapNodeSt *pUsedBlocksHead;// +0x14
};
static_assert(sizeof(CNetPacketHeapSt) == 0x18, "CNetPacketHeapSt mirror size");

struct SNetUnreliableQueueNodeSt { // 0x18
    SNetUnreliableQueueNodeSt *pNext;        // +0x00
    SNetUnreliableQueueNodeSt *pPrev;        // +0x04
    int32_t                    bIsDirectDPID;// +0x08
    uint32_t                   dwTarget;     // +0x0c
    uint32_t                   dwExpireTick; // +0x10
    SNetPacketHeaderSt        *pPacketBlock; // +0x14
};
static_assert(sizeof(SNetUnreliableQueueNodeSt) == 0x18, "SNetUnreliableQueueNodeSt mirror size");

struct SNetQueueListSt {        // 0x08
    SNetUnreliableQueueNodeSt *pHead; // +0x00
    SNetUnreliableQueueNodeSt *pTail; // +0x04
};
static_assert(sizeof(SNetQueueListSt) == 0x08, "SNetQueueListSt mirror size");

// Transport object, only the pools/queues/heap slots these tests reach are
// named; sizes verified by the offsets (game-file static_asserts pin them too).
struct CNetTransportSt {
    uint8_t          pad_000[0x230];                 // +0x000 vtable/playerTable/.../unk_220
    CFreeListPoolSt  freeListUnreliableNodes;        // +0x230
    SNetQueueListSt  unreliableQueues[3];            // +0x23c
    CFreeListPoolSt  freeListReliableNodes;          // +0x254
    SNetQueueListSt  reliableRetryQueue;             // +0x260
    int32_t          bCoalesceEnabled;               // +0x268
    uint8_t          pad_26c[0x30c - 0x26c];         // +0x26c coalesce buffers
    CNetPacketHeapSt packetHeap;                     // +0x30c
    uint8_t          pad_324[0x454 - 0x324];         // +0x324..+0x453
};
static_assert(sizeof(CNetTransportSt) == 0x454, "CNetTransportSt mirror size");
static_assert(offsetof(CNetTransportSt, freeListUnreliableNodes) == 0x230, "freeListUnreliableNodes");
static_assert(offsetof(CNetTransportSt, unreliableQueues) == 0x23c, "unreliableQueues");
static_assert(offsetof(CNetTransportSt, packetHeap) == 0x30c, "packetHeap");

// CNetTransport_RemoveAndFreeUnreliableNode (0x004107d0, thiscall ECX=self,
// stack {pQueue, pNode}, RET 8). FAST PATH (Argon audit OK) + this gate
// (P119h STEP 3). Queue topologies head/middle/tail x refcount NULL / >0 /
// <=0: after the call the compared buffers cover the unlink writes, the
// refcount DEC and the node recycle onto freeListUnreliableNodes +0x230
// (and via 0x00410860 on the <=0 branch: used-list unlink + free-list head
// take, since the test keeps the free list empty).
RE_SELFTEST(0x004107d0, "CNetTransport_RemoveAndFreeUnreliableNode", 300)
{
    typedef void (__attribute__((thiscall)) *RemoveNodeFn)(CNetTransportSt *, SNetQueueListSt *, SNetUnreliableQueueNodeSt *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));

    SNetQueueListSt *pQueue = (SNetQueueListSt *)st.buf(1, sizeof(SNetQueueListSt));
    st.fill(pQueue, sizeof(SNetQueueListSt));

    SNetUnreliableQueueNodeSt *pNode = (SNetUnreliableQueueNodeSt *)st.buf(2, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(pNode, sizeof(SNetUnreliableQueueNodeSt));

    SNetUnreliableQueueNodeSt *prevNode = (SNetUnreliableQueueNodeSt *)st.buf(3, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(prevNode, sizeof(SNetUnreliableQueueNodeSt));

    SNetUnreliableQueueNodeSt *nextNode = (SNetUnreliableQueueNodeSt *)st.buf(4, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(nextNode, sizeof(SNetUnreliableQueueNodeSt));

    // buffer 5: node-pointer slot (+0x00) then the packet header (+0x04)
    uint8_t *pktBuf = (uint8_t *)st.buf(5, sizeof(SNetPacketHeapNodeSt *) + sizeof(SNetPacketHeaderSt));
    st.fill(pktBuf, sizeof(SNetPacketHeapNodeSt *) + sizeof(SNetPacketHeaderSt));

    SNetPacketHeapNodeSt *heapNode = (SNetPacketHeapNodeSt *)st.buf(6, sizeof(SNetPacketHeapNodeSt));
    st.fill(heapNode, sizeof(SNetPacketHeapNodeSt));

    // Queue topology
    int qCase = (int)st.range(0, 3);
    if (qCase == 0) {
        pNode->pPrev = NULL;
        pNode->pNext = NULL;
        pQueue->pHead = pNode;
        pQueue->pTail = pNode;
    } else if (qCase == 1) {
        pNode->pPrev = NULL;
        pNode->pNext = nextNode;
        nextNode->pPrev = pNode;
        nextNode->pNext = NULL;
        pQueue->pHead = pNode;
        pQueue->pTail = nextNode;
    } else if (qCase == 2) {
        pNode->pPrev = prevNode;
        pNode->pNext = NULL;
        prevNode->pPrev = NULL;
        prevNode->pNext = pNode;
        pQueue->pHead = prevNode;
        pQueue->pTail = pNode;
    } else {
        pNode->pPrev = prevNode;
        pNode->pNext = nextNode;
        prevNode->pPrev = NULL;
        prevNode->pNext = pNode;
        nextNode->pPrev = pNode;
        nextNode->pNext = NULL;
        pQueue->pHead = prevNode;
        pQueue->pTail = nextNode;
    }

    // Packet block configuration
    int pktCase = (int)st.range(0, 2);
    if (pktCase == 0) {
        pNode->pPacketBlock = NULL;
    } else {
        SNetPacketHeaderSt *pHdr = (SNetPacketHeaderSt *)(pktBuf + sizeof(SNetPacketHeapNodeSt *));
        *(SNetPacketHeapNodeSt **)pktBuf = heapNode;
        pNode->pPacketBlock = pHdr;

        heapNode->pPrev = NULL;
        heapNode->pNext = NULL;
        pThis->packetHeap.pUsedBlocksHead = heapNode;
        pThis->packetHeap.pFreeBlocksHead = NULL;

        if (pktCase == 1) {
            pHdr->nRefCount = (int16_t)st.range(2, 10);
        } else {
            pHdr->nRefCount = (int16_t)((int32_t)st.range(0, 3) - 2);
        }
    }

    pThis->freeListUnreliableNodes.pFreeHead = NULL;

    st.call<RemoveNodeFn>(pThis, pQueue, pNode);
}

// CNetPacketHeap_FreeBlockByHeaderPtr (0x00410860, thiscall ECX=heap, stack
// ppBlockNode, RET 4). FAST PATH (Argon audit OK) + this gate (P119h STEP 3).
// Used-list topologies x empty free list / coalesce-after / coalesce-before /
// insert-before (all non-touching cases take the walk's tail-link then the
// head-reset fallback only via insert; the tail-append quirk is covered by
// the 0x00410a20 gate below).
RE_SELFTEST(0x00410860, "CNetPacketHeap_FreeBlockByHeaderPtr", 300)
{
    typedef void (__attribute__((thiscall)) *FreeBlockFn)(CNetPacketHeapSt *, SNetPacketHeapNodeSt **);

    CNetPacketHeapSt *heap = (CNetPacketHeapSt *)st.buf(0, sizeof(CNetPacketHeapSt));
    st.fill(heap, sizeof(CNetPacketHeapSt));

    SNetPacketHeapNodeSt *node = (SNetPacketHeapNodeSt *)st.buf(1, sizeof(SNetPacketHeapNodeSt));
    st.fill(node, sizeof(SNetPacketHeapNodeSt));

    SNetPacketHeapNodeSt *usedPrev = (SNetPacketHeapNodeSt *)st.buf(2, sizeof(SNetPacketHeapNodeSt));
    st.fill(usedPrev, sizeof(SNetPacketHeapNodeSt));

    SNetPacketHeapNodeSt *usedNext = (SNetPacketHeapNodeSt *)st.buf(3, sizeof(SNetPacketHeapNodeSt));
    st.fill(usedNext, sizeof(SNetPacketHeapNodeSt));

    SNetPacketHeapNodeSt *freeBlock = (SNetPacketHeapNodeSt *)st.buf(4, sizeof(SNetPacketHeapNodeSt));
    st.fill(freeBlock, sizeof(SNetPacketHeapNodeSt));

    SNetPacketHeapNodeSt *ptrNode = node;
    SNetPacketHeapNodeSt **ppNode = (SNetPacketHeapNodeSt **)st.buf(5, sizeof(SNetPacketHeapNodeSt *));
    *ppNode = ptrNode;

    // Set up used list links
    int usedCase = (int)st.range(0, 3);
    if (usedCase == 0) {
        node->pPrev = NULL;
        node->pNext = NULL;
        heap->pUsedBlocksHead = node;
    } else if (usedCase == 1) {
        node->pPrev = usedPrev;
        usedPrev->pNext = node;
        node->pNext = NULL;
    } else if (usedCase == 2) {
        node->pPrev = NULL;
        node->pNext = usedNext;
        usedNext->pPrev = node;
        heap->pUsedBlocksHead = node;
    } else {
        node->pPrev = usedPrev;
        usedPrev->pNext = node;
        node->pNext = usedNext;
        usedNext->pPrev = node;
    }

    // Set up free list links
    int freeCase = (int)st.range(0, 3);
    if (freeCase == 0) {
        heap->pFreeBlocksHead = NULL;
    } else {
        heap->pFreeBlocksHead = freeBlock;
        freeBlock->pPrev = NULL;
        freeBlock->pNext = NULL;

        uint8_t *base = (uint8_t *)0x10000000;
        uint32_t freeSize = (uint32_t)st.range(0x100, 0x1000);
        uint32_t nodeSize = (uint32_t)st.range(0x100, 0x1000);
        freeBlock->nSize = freeSize;
        node->nSize = nodeSize;

        if (freeCase == 1) {
            // Coalesce curEnd == nodeStart
            freeBlock->pData = base;
            node->pData = base + freeSize;
        } else if (freeCase == 2) {
            // Coalesce nodeEnd == curStart
            node->pData = base;
            freeBlock->pData = base + nodeSize;
        } else {
            // Insert before (nodeEnd < curStart)
            node->pData = base;
            freeBlock->pData = base + nodeSize + 0x100;
        }
    }

    st.call<FreeBlockFn>(heap, ppNode);
}

// CNetPacketHeap_FreeBlockByPayloadPtr (0x00410a20, thiscall ECX=heap, stack
// pPayload, RET 4). FAST PATH (Argon audit OK) + this gate (P119i STEP 3).
// Scenario 0x00410a20..0af4 covers: NULL payload, empty free list, coalesce
// after, coalesce before, insert-before at head, the tail-link walk that ends
// in the head-reset fallback (0x00410a8f: the list TRUNCATES to just this
// node - quirk kept), insert between two nodes, and coalesce with the second
// node of the chain.
RE_SELFTEST(0x00410a20, "CNetPacketHeap_FreeBlockByPayloadPtr", 500)
{
    typedef void (__attribute__((thiscall)) *FreeBlockByPayloadPtr_t)(CNetPacketHeapSt *, void *);

    CNetPacketHeapSt *heap = (CNetPacketHeapSt *)st.buf(0, sizeof(CNetPacketHeapSt));
    st.fill(heap, sizeof(CNetPacketHeapSt));

    uint8_t *rawHeap = (uint8_t *)st.buf(1, 256);
    st.fill(rawHeap, 256);

    uint8_t *payloadBuf = (uint8_t *)st.buf(2, 64);
    st.fill(payloadBuf, 64);

    SNetPacketHeapNodeSt *nodes = (SNetPacketHeapNodeSt *)st.buf(3, 6 * sizeof(SNetPacketHeapNodeSt));
    st.fill(nodes, 6 * sizeof(SNetPacketHeapNodeSt));

    // Test NULL payload occasionally (5% chance)
    if (st.range(0, 19) == 0) {
        st.call<FreeBlockByPayloadPtr_t>(heap, (void *)NULL);
        return;
    }

    void *pPayload = payloadBuf + 4;
    *(SNetPacketHeapNodeSt **)payloadBuf = &nodes[0];

    // Setup used-list linkage for nodes[0]
    if (st.range(0, 1)) {
        nodes[0].pPrev = &nodes[1];
        nodes[1].pNext = &nodes[0];
        nodes[1].pPrev = NULL;
        heap->pUsedBlocksHead = &nodes[1];
    } else {
        nodes[0].pPrev = NULL;
        heap->pUsedBlocksHead = &nodes[0];
    }
    if (st.range(0, 1)) {
        nodes[0].pNext = &nodes[2];
        nodes[2].pPrev = &nodes[0];
        nodes[2].pNext = NULL;
    } else {
        nodes[0].pNext = NULL;
    }

    // Free pool head
    heap->freeListNodes.pFreeHead = &nodes[5];
    nodes[5].pNext = NULL;

    // Pick scenario for free list to exercise all branches
    uint32_t scenario = st.range(0, 6);
    switch (scenario) {
    case 0:
        // Empty free list
        heap->pFreeBlocksHead = NULL;
        nodes[0].pData = rawHeap + 32;
        nodes[0].nSize = 32;
        break;

    case 1:
        // Coalesce after existing node: [nodes[3]: 32..64] + [nodes[0]: 64..96]
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 32;
        nodes[3].nSize = 32;
        nodes[3].pNext = NULL;
        nodes[3].pPrev = NULL;
        nodes[0].pData = rawHeap + 64;
        nodes[0].nSize = 32;
        break;

    case 2:
        // Coalesce before existing node: [nodes[0]: 32..64] + [nodes[3]: 64..96]
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 64;
        nodes[3].nSize = 32;
        nodes[3].pNext = NULL;
        nodes[3].pPrev = NULL;
        nodes[0].pData = rawHeap + 32;
        nodes[0].nSize = 32;
        break;

    case 3:
        // Insert before existing node (head): [nodes[0]: 16..32] < [nodes[3]: 64..96]
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 64;
        nodes[3].nSize = 32;
        nodes[3].pNext = NULL;
        nodes[3].pPrev = NULL;
        nodes[0].pData = rawHeap + 16;
        nodes[0].nSize = 16;
        break;

    case 4:
        // Append after end of list: [nodes[3]: 16..32] < [nodes[0]: 64..96]
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 16;
        nodes[3].nSize = 16;
        nodes[3].pNext = NULL;
        nodes[3].pPrev = NULL;
        nodes[0].pData = rawHeap + 64;
        nodes[0].nSize = 32;
        break;

    case 5:
        // Insert between two existing nodes: nodes[3] (16..32) -> nodes[0] (48..64) -> nodes[4] (96..128)
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 16;
        nodes[3].nSize = 16;
        nodes[3].pNext = &nodes[4];
        nodes[3].pPrev = NULL;
        nodes[4].pData = rawHeap + 96;
        nodes[4].nSize = 32;
        nodes[4].pNext = NULL;
        nodes[4].pPrev = &nodes[3];
        nodes[0].pData = rawHeap + 48;
        nodes[0].nSize = 16;
        break;

    case 6:
        // Coalesce before second node: nodes[3] (16..32) -> nodes[4] (96..128), nodes[0] (64..96) coalesces with nodes[4]
        heap->pFreeBlocksHead = &nodes[3];
        nodes[3].pData = rawHeap + 16;
        nodes[3].nSize = 16;
        nodes[3].pNext = &nodes[4];
        nodes[3].pPrev = NULL;
        nodes[4].pData = rawHeap + 96;
        nodes[4].nSize = 32;
        nodes[4].pNext = NULL;
        nodes[4].pPrev = &nodes[3];
        nodes[0].pData = rawHeap + 64;
        nodes[0].nSize = 32;
        break;
    }

    st.call<FreeBlockByPayloadPtr_t>(heap, pPayload);
}

// ---- P119k (session 351): dispatcher pre-send hook gate ------------------
// NOT TESTABLE per P119j STEP 1: 0x00410b00 CNetTransport_FlushUnreliableSend-
// Queue needs IDirectPlay3A Send/GetPlayerCaps calls and the live packet heap;
// it was checked against decomp/strat_all.asm in the game file instead.
// REVERSED by 136c chunk 3 (session 365): an RE_SELFTEST(0x00410b00) is in the
// chunk-3 block at the end of this file - the DP calls mock on g_dpVtbl5260
// and the refcount<=0 free needs only the static heapNodes fixture (the
// 0x00410860 gate's shape), no live heap.
// mirrors of the file-local dispatcher views in src/game/net_transport.cpp
struct CNetPacketHandlerVtblSt {        // 0x10, handler vtable
    void     *(__attribute__((thiscall)) *ScalarDeletingDtor)(void *pThis, uint32_t flags); // +0x00
    uint32_t  (__attribute__((thiscall)) *HandlePacket)(void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint32_t dwOpcode, void *pBody); // +0x04
    void      (__attribute__((thiscall)) *Update)(void *pThis, void *pTransport);           // +0x08
    void      (__attribute__((thiscall)) *PreSendHook)(void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo, uint32_t dwOpcode, void *pBody); // +0x0c
};
static_assert(sizeof(CNetPacketHandlerVtblSt) == 0x10, "CNetPacketHandlerVtblSt mirror size");

struct CNetPacketHandlerSt {            // 0x10
    CNetPacketHandlerVtblSt *vtable;    // +0x00
    int32_t                  bHasUpdate;      // +0x04
    int32_t                  bHasPreSendHook; // +0x08
    int32_t                  bHasOtherHook;   // +0x0c
};
static_assert(sizeof(CNetPacketHandlerSt) == 0x10, "CNetPacketHandlerSt mirror size");

struct SNetHandlerEntrySt {             // 0x0c
    uint32_t uWireOpcode;               // +0x00
    void    *pfnFactory;                // +0x04
    void    *pHandlerObj;               // +0x08
};
static_assert(sizeof(SNetHandlerEntrySt) == 0x0c, "SNetHandlerEntrySt mirror size");

struct CNetPacketDispatcherSt {         // 0x18
    CDynArraySt         *pArray;         // +0x00
    SNetHandlerEntrySt  *pSortedTable;   // +0x04
    int32_t              nSortedCount;   // +0x08
    int32_t              bNeedsRebuild;  // +0x0c
    int32_t              bHasPreSendHooks;  // +0x10
    int32_t              bHasPostSendHooks; // +0x14
};
static_assert(sizeof(CNetPacketDispatcherSt) == 0x18, "CNetPacketDispatcherSt mirror size");


// counts every PreSendHook invocation into handler+0x04 (compared buffer).
// M144-18 arm switch (a DLL static, never compared): only the 0x00410da0 gate
// raises it, so the other users of this mock (lines 3455 / 3700) stay untouched.
static int s_stMutateDpidFrom = 0;

static void __attribute__((thiscall)) StMockPreSendHook(
    void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo,
    uint32_t dwOpcode, void *pBody)
{
    (void)pTransport; (void)pDpidTo; (void)dwOpcode; (void)pBody;
    CNetPacketHandlerSt *h = (CNetPacketHandlerSt *)pThis;
    h->bHasUpdate++;
    // M144-18 RELOAD arm: the 1998 coalesced bundle loop reloads *pDpidFrom for
    // every sub-packet (0x00410ecf `8b13 MOV EDX,[EBX]` pushed to 0x00411100 at
    // 0x00410ed7, 0x00410ee6 `8b03 MOV EAX,[EBX]` for the body-choice TEST/JZ,
    // 0x00410ef1 `8b03 MOV EAX,[EBX]` pushed to 0x004110e0 at 0x00410ef4), and
    // this hook gets that same non-const pointer (PUSH EBX at 0x00410f21,
    // CALL [EDX+0xc] at 0x00410f23). Flipping it from PLAYER (non-zero, the
    // sub-packet opcode is byte0 & 0x7f) to SERVER (zero, the opcode is the
    // 4-byte value at sub-packet+0) in the FIRST hook call makes iteration 2
    // resolve a different opcode (byte0 vs the dword, whose upper bytes come
    // from st.fill) - a rebuild that caches *pDpidFrom before the loop keeps
    // the player reading and its handler table lookup differs.
    if (s_stMutateDpidFrom != 0 && h->bHasUpdate == 1 && pDpidFrom != NULL) {
        *pDpidFrom = 0u;
    }
}

// CNetPacketDispatcher_InvokePreSendHooks (0x00410da0, thiscall ECX=self,
// stack {transport, &from, &to, pkt}, RET 0x10). FAST PATH (Argon audit OK) +
// this gate (P119k STEP 3, adapted). Covers the dirty-table branch (pArray NULL
// / pArray with count 0: the refresh + flag reset; factory/dtor calls need the
// CRT heap and stay out), the bHasPreSendHooks==0 early return, the plain-packet
// dispatch (found / not-found opcode, server dword opcode vs player byte,
// reliable byte 0x80) and the coalesced-bundle walk (count 0/1/2, sub-packet
// opcodes found/missing, sub-entry step).
// The lazy NetOpcodeTable_Initialize (0x00407520) branch is NOT taken: it CRT_
// mallocs a 0x100 map whose pointer would land in .data and differ per side, so
// the gate is pinned non-zero and the map points at a test buffer (same choice
// as st_net_sync.cpp:197-211).
RE_SELFTEST(0x00410da0, "CNetPacketDispatcher_InvokePreSendHooks", 300)
{
    typedef void (__attribute__((thiscall)) *InvokePreSendHooks_t)(
        CNetPacketDispatcherSt *, void *, uint32_t *, uint32_t *, uint8_t *);

    uint8_t *wireMap = (uint8_t *)st.buf(7, 0x100);
    st.fill(wireMap, 0x100);
    wireMap[2] = 0x7e;   // coalesce marker: below 0x80 (player byte & 0x7f must
                         // still match it) and outside the opcodes used below
    g_abyWireOpcodeTable_573d3c = wireMap;
    g_bNetOpcodeTableInit_573d38 = 1;
    uint32_t marker = wireMap[2];

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));

    void *transport = st.buf(1, 0x454);
    st.fill(transport, 0x454);

    uint32_t *dpids = (uint32_t *)st.buf(2, 2 * sizeof(uint32_t));
    dpids[0] = st.range(0, 1) ? 0u : st.range(1, 50);
    dpids[1] = st.range(0, 50);

    uint8_t *pkt = (uint8_t *)st.buf(3, 128);
    st.fill(pkt, 128);
    s_stMutateDpidFrom = (int)st.range(0, 1);   // M144-18 *pDpidFrom-reload arm

    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(4, 2 * sizeof(SNetHandlerEntrySt));
    st.fill(entries, 2 * sizeof(SNetHandlerEntrySt));

    CNetPacketHandlerSt *handlers = (CNetPacketHandlerSt *)st.buf(5, 2 * sizeof(CNetPacketHandlerSt));
    st.fill(handlers, 2 * sizeof(CNetPacketHandlerSt));

    CNetPacketHandlerVtblSt *vtables = (CNetPacketHandlerVtblSt *)st.buf(6, 2 * sizeof(CNetPacketHandlerVtblSt));
    st.fill(vtables, 2 * sizeof(CNetPacketHandlerVtblSt));

    for (int i = 0; i < 2; ++i) {
        vtables[i].PreSendHook = StMockPreSendHook;
        handlers[i].vtable = &vtables[i];
        handlers[i].bHasUpdate = 0;
        handlers[i].bHasPreSendHook = (int32_t)st.range(0, 1);
        handlers[i].bHasOtherHook = (int32_t)st.range(0, 1);
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = &handlers[i];
    }
    entries[0].uWireOpcode = 0x10;
    entries[1].uWireOpcode = 0x20;

    // dispatcher state: 0 = rebuild with pArray NULL, 1 = rebuild with an empty
    // array, else ready with the two entries above.
    uint32_t dispCase = st.range(0, 3);
    if (dispCase == 0) {
        disp->bNeedsRebuild = 1;
        disp->pArray = NULL;
    } else if (dispCase == 1) {
        CDynArraySt *arr = (CDynArraySt *)(pkt + 96);   // inside the packet buffer
        arr->pData = entries;
        arr->nCount = 0;
        disp->bNeedsRebuild = 1;
        disp->pArray = arr;
    } else {
        disp->bNeedsRebuild = 0;
        disp->pArray = NULL;
        disp->pSortedTable = entries;
        disp->nSortedCount = 2;
        disp->bHasPreSendHooks = (int32_t)st.range(0, 1);
        disp->bHasPostSendHooks = (int32_t)st.range(0, 1);
    }

    // M144-18 *pDpidFrom-reload arm: make the hook path CERTAIN while the arm is
    // on (a bundle of exactly two sub-packets, a dispatcher with pre-send hooks
    // and two handlers that have one), so the mock hook really mutates
    // *pDpidFrom before the second iteration.
    if (s_stMutateDpidFrom != 0) {
        disp->bNeedsRebuild = 0;
        disp->pArray = NULL;
        disp->pSortedTable = entries;
        disp->nSortedCount = 2;
        disp->bHasPreSendHooks = 1;
        disp->bHasPostSendHooks = 0;
        handlers[0].bHasPreSendHook = 1;
        handlers[1].bHasPreSendHook = 1;
        dpids[0] = 0x11223344u;      // player frame (non-zero) - the hook flips it to 0
    }

    // packet under the hook: coalesced bundle or single packet
    if (s_stMutateDpidFrom != 0 || st.range(0, 1)) {
        if (dpids[0] == 0) {
            *(uint32_t *)pkt = marker;
        } else {
            pkt[0] = (uint8_t)marker;
        }
        int16_t subCount = (s_stMutateDpidFrom != 0) ? 2 : (int16_t)st.range(0, 2);
        *(int16_t *)(pkt + 1) = subCount;
        if (subCount >= 1) {
            *(int16_t *)(pkt + 3) = 16;              // entry step
            uint8_t *sub0 = pkt + 5;
            uint8_t op = (uint8_t)(s_stMutateDpidFrom != 0 ? 0x10
                    : (st.range(0, 2) == 0 ? 0x10 : (st.range(0, 1) ? 0x20 : 0x55)));
            uint8_t rel = (uint8_t)(st.range(0, 1) ? 0x80 : 0x00);
            if (dpids[0] == 0) {
                *(uint32_t *)sub0 = op;
            } else {
                sub0[0] = (uint8_t)(op | rel);
            }
        }
        if (subCount >= 2) {
            *(int16_t *)(pkt + 19) = 16;
            uint8_t *sub1 = pkt + 21;
            uint8_t op = (uint8_t)(st.range(0, 2) == 0 ? 0x10 : (st.range(0, 1) ? 0x20 : 0x55));
            uint8_t rel = (uint8_t)(st.range(0, 1) ? 0x80 : 0x00);
            if (dpids[0] == 0) {
                *(uint32_t *)sub1 = op;
            } else {
                sub1[0] = (uint8_t)(op | rel);
            }
        }
    } else {
        // an opcode that is not the coalesce marker
        uint8_t op = (uint8_t)(st.range(0, 2) == 0 ? 0x10 : (st.range(0, 1) ? 0x20 : 0x55));
        if ((uint32_t)op == marker) {
            op = 0x55;
        }
        if ((uint32_t)op == marker) {
            op = 0x33;
        }
        uint8_t rel = (uint8_t)(st.range(0, 1) ? 0x80 : 0x00);
        if (dpids[0] == 0) {
            *(uint32_t *)pkt = op;
        } else {
            pkt[0] = (uint8_t)(op | rel);
        }
    }

    st.call<InvokePreSendHooks_t>(disp, transport, &dpids[0], &dpids[1], pkt);
}

// ===========================================================================
// I68 P120a chunk (session 357): CNetPacketDispatcher_BinarySearchHandlerByOpcode,
// NetPacket_ExtractOpcode, NetPacket_IsReliableFlagSet (0x00410fb0 / 0x004110e0 /
// 0x00411100). FAST PATH (Argon audit OK) + these gates. The other three P120a
// functions (0x00411000, 0x00411060, 0x004114c0) are NOT TESTABLE: factory /
// vtable-dtor calls and the IDirectPlay3A send path; checked against the asm
// instead (see the comments in src/game/net_transport.cpp).
// ===========================================================================

// 0x00410fb0 thiscall(CNetPacketDispatcherSt *ECX, int32_t wireOpcode), RET 4.
// Builds a sorted unique-opcode table of n entries, then searches for a present
// or absent key. A hit returns a pointer into st's own (same-address both sides)
// array, so ret(res) plus the compared buffers pin index correctness.
RE_SELFTEST(0x00410fb0, "CNetPacketDispatcher_BinarySearchHandlerByOpcode", 300)
{
    typedef SNetHandlerEntrySt *(__attribute__((thiscall)) *Search_t)(CNetPacketDispatcherSt *, int32_t);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *arr = (SNetHandlerEntrySt *)st.buf(1, 17 * sizeof(SNetHandlerEntrySt));
    st.fill(arr, 17 * sizeof(SNetHandlerEntrySt));

    int32_t n = (int32_t)st.range(0, 16);
    uint32_t op = st.range(1, 20);
    for (int32_t i = 0; i < n; ++i) {
        arr[i].uWireOpcode = op;
        op += st.range(1, 20);          // strictly increasing -> sorted, unique
    }
    // M144-19 (the SIGNEDNESS rows on the two post-send walkers): the 1998 search
    // compares the key UNSIGNED (0x00410fcd CMP ECX,EDI / 0x00410fd1 JNC), so a
    // table with keys >= 0x80000000 must still be found. 0x10 < 0x20 <
    // 0x80000020 < 0xFFFFFF00 is sorted unsigned only; a signed int32_t compare
    // would walk the wrong half and miss (the old arms never drew a high-bit key).
    if ((st.index % 4) == 3) {
        n = 4;
        arr[0].uWireOpcode = 0x10u;
        arr[1].uWireOpcode = 0x20u;
        arr[2].uWireOpcode = 0x80000020u;
        arr[3].uWireOpcode = 0xFFFFFF00u;
        op = 0x80000021u;               // the "absent key" value for this arm
    }
    disp->pSortedTable = arr;
    disp->nSortedCount = n;

    int32_t key;
    if (n > 0 && st.range(0, 1) != 0) {
        key = (int32_t)arr[st.range(0, (uint32_t)(n - 1))].uWireOpcode; // a present key
    } else {
        key = (int32_t)op + 1;                                          // an absent key
    }
    SNetHandlerEntrySt *res = st.call<Search_t>(disp, key);
    st.ret(res);
}

// 0x004110e0 __stdcall(uint32_t dpidFrom, const uint8_t *pPacket), RET 8:
// dpidFrom ? pPacket[0] & 0x7f : *(uint32_t *)pPacket.
RE_SELFTEST(0x004110e0, "NetPacket_ExtractOpcode", 300)
{
    typedef uint32_t (__stdcall *T)(uint32_t, const uint8_t *);
    uint32_t dpid = (st.range(0, 2) == 0) ? 0 : st.range(1, 0xFFFFFFFFu);
    uint8_t *pkt = (uint8_t *)st.buf(0, 8);
    st.fill(pkt, 8);
    st.ret(st.call<T>(dpid, pkt));
}

// 0x00411100 __stdcall(uint32_t dpidFrom, const uint8_t *pPacket), RET 8:
// dpidFrom ? pPacket[0] >> 7 : 0.
RE_SELFTEST(0x00411100, "NetPacket_IsReliableFlagSet", 300)
{
    typedef uint32_t (__stdcall *T)(uint32_t, const uint8_t *);
    uint32_t dpid = (st.range(0, 2) == 0) ? 0 : st.range(1, 0xFFFFFFFFu);
    uint8_t *pkt = (uint8_t *)st.buf(0, 8);
    st.fill(pkt, 8);
    st.ret(st.call<T>(dpid, pkt));
}

// ===========================================================================
// I68 P120b chunk (session 358): the post-send hook walkers 0x004119c0 /
// 0x00411a60 (FAST PATH, Argon audit found nothing) gated here. The third
// P120b function CNetTransport_DirectPlaySendRaw 0x00411b60 had NO gate then
// (IDirectPlay3A Send / GetPlayerCaps COM calls, checked against the asm
// instead); it got its RE_SELFTEST in 136c chunk 3 (session 365, end of
// this file) on the mock g_dpVtbl5260 pool.
// Both walkers take (dispatcher, transport, &from, &to, packet), look the
// opcode up in the dispatcher's sorted table and, through the capability flag
// at handler+0x08, call vtable slot +0x0c. This mock counts the calls into
// handler+0x04 AND flips a byte at the body pointer it receives, so a wrong
// payload offset shows up in the compared buffers.
// ===========================================================================

static void __attribute__((thiscall)) StMockPostSendHook(
    void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo,
    uint32_t dwOpcode, void *pBody)
{
    (void)pTransport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    ((CNetPacketHandlerSt *)pThis)->bHasUpdate++;
    if (pBody != NULL) {
        ((uint8_t *)pBody)[0] ^= 0x5a;
    }
}

// 0x004119c0: thiscall(CNetPacketDispatcherSt *ECX, void *transport,
// uint32_t *from, uint32_t *to, uint8_t *pkt), RET 0x10. One packet: the
// opcode comes from byte 0 with the reliable flag in bit 7 (player frame) or
// from a dword (server frame); the search hits entry 0, hits entry 1 or
// misses, and the handler +0x08 gate decides whether the hook runs.
RE_SELFTEST(0x004119c0, "CNetPacketDispatcher_InvokePostSendHookSingle", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(
        CNetPacketDispatcherSt *, void *, uint32_t *, uint32_t *, uint8_t *);

    CNetPacketDispatcherSt *disp =
        (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));

    SNetHandlerEntrySt *entries =
        (SNetHandlerEntrySt *)st.buf(1, 2 * sizeof(SNetHandlerEntrySt));
    st.fill(entries, 2 * sizeof(SNetHandlerEntrySt));

    CNetPacketHandlerSt *handlers =
        (CNetPacketHandlerSt *)st.buf(2, 2 * sizeof(CNetPacketHandlerSt));
    st.fill(handlers, 2 * sizeof(CNetPacketHandlerSt));

    CNetPacketHandlerVtblSt *vtables =
        (CNetPacketHandlerVtblSt *)st.buf(3, 2 * sizeof(CNetPacketHandlerVtblSt));
    st.fill(vtables, 2 * sizeof(CNetPacketHandlerVtblSt));

    for (int i = 0; i < 2; ++i) {
        vtables[i].PreSendHook = StMockPostSendHook;
        handlers[i].vtable = &vtables[i];
        handlers[i].bHasUpdate = 0;                          // invocation count
        handlers[i].bHasPreSendHook = (int32_t)st.range(0, 1);   // the +0x08 gate
        handlers[i].bHasOtherHook = (int32_t)st.range(0, 1);
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = &handlers[i];
    }
    entries[0].uWireOpcode = 0x10;
    entries[1].uWireOpcode = 0x20;
    disp->pSortedTable = entries;
    disp->nSortedCount = 2;
    disp->bNeedsRebuild = 0;

    uint32_t *dpids = (uint32_t *)st.buf(4, 2 * sizeof(uint32_t));
    dpids[0] = st.range(0, 1) ? 0u : st.range(1, 50);
    dpids[1] = st.range(0, 50);

    uint8_t *pkt = (uint8_t *)st.buf(5, 64);
    st.fill(pkt, 64);

    uint8_t op = (uint8_t)(st.range(0, 2) == 0 ? 0x10
                          : (st.range(0, 1) ? 0x20 : 0x55));
    uint8_t rel = (uint8_t)(st.range(0, 1) ? 0x80 : 0x00);
    if (dpids[0] == 0) {
        *(uint32_t *)pkt = op;
    } else {
        pkt[0] = (uint8_t)(op | rel);
    }
    // M144-19 signedness arm: server frame (dpidFrom == 0 -> MOV EDI,[ESI] at
    // 0x004119f3 reads the FULL dword key) with bit 31 set; the table stays
    // unsigned-sorted (0x10 < 0x80000020), so the 1998 JNC search hits entry 1
    // while an int32_t compare in the C helper would miss.
    if ((st.index % 4) == 3) {
        dpids[0] = 0;
        entries[1].uWireOpcode = 0x80000020u;
        *(uint32_t *)pkt = 0x80000020u;
    }

    void *transport = st.buf(6, 0x454);
    st.fill(transport, 0x454);

    st.call<Fn>(disp, transport, &dpids[0], &dpids[1], pkt);
}

// 0x00411a60: same convention, walking a coalesced bundle: SIGNED int16 sub-
// packet count at pkt+1, first sub-entry at pkt+3, body = sub-entry+2, step
// += (int16)[sub-entry]. 0..3 sub-packets, each hitting entry 0, entry 1 or
// nothing.
RE_SELFTEST(0x00411a60, "CNetPacketDispatcher_InvokePostSendHookBundle", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(
        CNetPacketDispatcherSt *, void *, uint32_t *, uint32_t *, uint8_t *);

    CNetPacketDispatcherSt *disp =
        (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));

    SNetHandlerEntrySt *entries =
        (SNetHandlerEntrySt *)st.buf(1, 2 * sizeof(SNetHandlerEntrySt));
    st.fill(entries, 2 * sizeof(SNetHandlerEntrySt));

    CNetPacketHandlerSt *handlers =
        (CNetPacketHandlerSt *)st.buf(2, 2 * sizeof(CNetPacketHandlerSt));
    st.fill(handlers, 2 * sizeof(CNetPacketHandlerSt));

    CNetPacketHandlerVtblSt *vtables =
        (CNetPacketHandlerVtblSt *)st.buf(3, 2 * sizeof(CNetPacketHandlerVtblSt));
    st.fill(vtables, 2 * sizeof(CNetPacketHandlerVtblSt));

    for (int i = 0; i < 2; ++i) {
        vtables[i].PreSendHook = StMockPostSendHook;
        handlers[i].vtable = &vtables[i];
        handlers[i].bHasUpdate = 0;
        handlers[i].bHasPreSendHook = (int32_t)st.range(0, 1);
        handlers[i].bHasOtherHook = (int32_t)st.range(0, 1);
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = &handlers[i];
    }
    entries[0].uWireOpcode = 0x10;
    entries[1].uWireOpcode = 0x20;
    disp->pSortedTable = entries;
    disp->nSortedCount = 2;
    disp->bNeedsRebuild = 0;

    uint32_t *dpids = (uint32_t *)st.buf(4, 2 * sizeof(uint32_t));
    dpids[0] = st.range(0, 1) ? 0u : st.range(1, 50);
    dpids[1] = st.range(0, 50);

    uint8_t *pkt = (uint8_t *)st.buf(5, 64);
    st.fill(pkt, 64);

    int16_t subCount = (int16_t)st.range(0, 3);
    *(int16_t *)(pkt + 1) = subCount;
    uint8_t *pSub = pkt + 3;
    for (int16_t i = 0; i < subCount; ++i) {
        *(int16_t *)pSub = 14;                    // entry step
        uint8_t *pBody = pSub + 2;
        uint8_t op = (uint8_t)(st.range(0, 2) == 0 ? 0x10
                              : (st.range(0, 1) ? 0x20 : 0x55));
        uint8_t rel = (uint8_t)(st.range(0, 1) ? 0x80 : 0x00);
        if (dpids[0] == 0) {
            *(uint32_t *)pBody = op;
        } else {
            pBody[0] = (uint8_t)(op | rel);
        }
        pSub += 14;
    }
    // M144-19 signedness arm (same as the single walker): force a server frame so
    // the key is the whole dword (0x00411ac1 MOV EDI,[EAX]), and make the first
    // record's dword 0x80000020 against an unsigned-sorted table.
    if ((st.index % 4) == 3 && subCount > 0) {
        dpids[0] = 0;
        entries[1].uWireOpcode = 0x80000020u;
        *(uint32_t *)(pkt + 5) = 0x80000020u;      // first record body = pkt+3+2
    }

    void *transport = st.buf(6, 0x454);
    st.fill(transport, 0x454);

    st.call<Fn>(disp, transport, &dpids[0], &dpids[1], pkt);
}

// I68 chunk 3 (P120c, session 359) NOT TESTABLE per STEP 1, ASM-CHECKED IN
// FULL against decomp/strat_all.asm in src/game/net_transport.cpp instead:
//   0x00411d80 - CNetTransport_DirectPlaySendRaw (0x00411b60, live DirectPlay
//     session) and the player-table CRITICAL_SECTION.
//   0x00411f80 - Enter/LeaveCriticalSection on the table CS (+0x30): the
//     critsec reason of the 0x0040efa0 note above applies (st_net_transport.cpp:5).
//   0x00412070 - callees 0x00414480/0x00414570 walk the live unreliable/
//     reliable queue lists (heap-allocated nodes).
//   0x004120c0 - CRT_malloc 0x005230f0 + CDynArray_InsertAt 0x00409c40 heap
//     side effects (0x0040f900 note above).

// SCoalesceSendBuffer (0x20): ../game/net_transport.h (H2, session 185; one definition).

// SCoalesceSendBuffer_AppendPacket (0x00411fe0, thiscall ECX=buf, args
// {pData, nSize}, RET 8): 0 iff nSize+2 > nRemaining (SIGNED); else bumps the
// count word at [pBundleHdr+1], writes the (nSize+2) length word at
// pBuffer+nOffset, copies nSize payload bytes after it and advances nOffset /
// nDecreases nRemaining. FAST PATH (P120c STEP 3 test, Argon audit OK).
RE_SELFTEST(0x00411fe0, "SCoalesceSendBuffer_AppendPacket", 300)
{
    typedef int32_t (__attribute__((thiscall)) *AppendPacketFn)(
        SCoalesceSendBuffer *, const uint8_t *, uint32_t);

    SCoalesceSendBuffer *buf =
        (SCoalesceSendBuffer *)st.buf(0, sizeof(SCoalesceSendBuffer));
    st.fill(buf, sizeof(SCoalesceSendBuffer));

    const size_t maxData = 1024;
    uint8_t *backingData = (uint8_t *)st.buf(1, maxData);
    st.fill(backingData, maxData);

    uint8_t *backingHdr = (uint8_t *)st.buf(2, 16);
    st.fill(backingHdr, 16);

    uint8_t *packetData = (uint8_t *)st.buf(3, 256);
    st.fill(packetData, 256);

    buf->pBuffer = backingData;
    buf->pBundleHdr = backingHdr;
    buf->nCapacity = (uint32_t)maxData;

    // keep offset + (len+2) <= maxData so the copy cannot hit the guard page
    uint32_t off = st.range(0, 512);
    buf->nOffset = (int32_t)off;
    buf->nRemaining = (int32_t)st.range(0, 500);

    uint32_t len = st.range(0, 200);
    st.ret(st.call<AppendPacketFn>(buf, packetData, len));
}

// SCoalesceSendBuffer_Reset (0x00412040, thiscall ECX=buf, arg1 dwNow,
// RET 4): clears the count word at [pBundleHdr+1], zeroes nPendingFails,
// sets nRemaining = nCapacity-3, nOffset = 3 and dwDeadlineTick = now+0x21.
// FAST PATH (P120c STEP 3 test, Argon audit OK).
RE_SELFTEST(0x00412040, "SCoalesceSendBuffer_Reset", 300)
{
    typedef void (__attribute__((thiscall)) *ResetFn)(SCoalesceSendBuffer *, uint32_t);

    SCoalesceSendBuffer *buf =
        (SCoalesceSendBuffer *)st.buf(0, sizeof(SCoalesceSendBuffer));
    st.fill(buf, sizeof(SCoalesceSendBuffer));

    uint8_t *hdr = (uint8_t *)st.buf(1, 16);
    st.fill(hdr, 16);

    buf->pBundleHdr = hdr;
    buf->nCapacity = st.range(3, 4096);
    uint32_t now = st.rand();
    st.call<ResetFn>(buf, now);
}

// DPlay_ErrorToString (0x00412540, fastcall ECX=hr, plain RET):
// Maps DirectPlay HRESULTs to constant string pointers in the exe's .rdata
// section. Returns NULL for 0 and 0x88770118, generic string 0x541860 for
// unmapped codes. FAST PATH (P120d STEP 3 test, Argon audit OK).
typedef const char *(__attribute__((fastcall)) *DPlay_ErrorToString_Fn)(uint32_t);

RE_SELFTEST(0x00412540, "DPlay_ErrorToString", 300)
{
    static const uint32_t knownErrors[] = {
        0x00000000u,
        0x80004001u,
        0x80004002u,
        0x80004005u,
        0x80040110u,
        0x8007000eu,
        0x80070057u,
        0x88770005u,
        0x8877000au,
        0x88770014u,
        0x8877001eu,
        0x88770028u,
        0x88770032u,
        0x8877003cu,
        0x88770046u,
        0x88770050u,
        0x8877005au,
        0x88770078u,
        0x88770082u,
        0x88770096u,
        0x887700a0u,
        0x887700aau,
        0x887700beu,
        0x887700c8u,
        0x887700d2u,
        0x887700dcu,
        0x887700e6u,
        0x887700f0u,
        0x887700fau,
        0x8877010eu,
        0x88770118u,
        0x8877012cu,
        0x88770136u,
        0x887703e8u,
        0x887703f2u,
        0x887703fcu,
        0x88770406u,
        0x8877041au,
        0x8877042eu
    };

    uint32_t hr;
    if (st.range(0, 1) == 0) {
        uint32_t idx = st.range(0, sizeof(knownErrors) / sizeof(knownErrors[0]) - 1);
        hr = knownErrors[idx];
        if (st.range(0, 3) == 0) {
            hr += (uint32_t)st.range(0, 2) - 1;   // near-miss: unmapped neighbour
        }
    } else {
        hr = st.rand();
    }

    const char *msg = st.call<DPlay_ErrorToString_Fn>(hr);
    st.ret(msg);
}

// Mirrors for CNetPlayerTable_SetLocalPlayerDPID (field offsets identical
// to the file-local CNetPlayerTable in src/game/net_transport.cpp, refined
// session 360; slot entries are mpsetup.h SNetPlayerTableEntry, stride 0x20).
struct NetPlayerSlot {
    uint32_t dpid;      // +0x00
    char     name[20];  // +0x04
    uint8_t  unk_18[8]; // +0x18
};

struct NetPlayerTable {
    void            *owner;        // +0x00
    uint32_t         unk_04;       // +0x04
    NetPlayerSlot   *slots;        // +0x08
    uint32_t         unk_0c;       // +0x0c
    int32_t          count;        // +0x10
    int32_t          maxPlayers;   // +0x14
    void            *cb[4];        // +0x18
    uint32_t         localDpid;    // +0x28
    int32_t          localSlot;    // +0x2c
    CRITICAL_SECTION cs;           // +0x30
};
static_assert(sizeof(NetPlayerTable) == 0x48, "NetPlayerTable mirror size");
static_assert(offsetof(NetPlayerTable, cs) == 0x30, "NetPlayerTable mirror cs");

// CNetPlayerTable_SetLocalPlayerDPID (0x00412a40, thiscall ECX=self, RET 4):
// Stores local DPID at +0x28. If localSlot (+0x2c) < 0 and dpid != 0, enters
// the CS at +0x30, searches slots[0..count) for a matching dpid, leaves the
// CS, stores the index (or -1) into localSlot, and on a hit ANDs
// g_SlotMasks[idx] (0x005423b8) into the three mask globals 0x005745b4/b8/bc
// (compared by the runner as part of .data). FAST PATH (P120e STEP 3 test,
// Argon audit OK). The CS is a static-init one (memset 0 + LockCount -1):
// Enter/Leave without contention write no OS pointers into the buffer.
RE_SELFTEST(0x00412a40, "CNetPlayerTable_SetLocalPlayerDPID", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *, const uint32_t *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    uint32_t *dpidPtr = (uint32_t *)st.buf(1, sizeof(uint32_t));
    uint32_t dpid = st.rand();
    if (st.range(0, 5) == 0) {
        dpid = 0; // exercise dpid == 0 early return
    }
    *dpidPtr = dpid;

    // localSlot >= 0 causes early return; -1 runs the slot search
    if (st.range(0, 3) == 0) {
        table->localSlot = (int32_t)st.range(0, 7);
    } else {
        table->localSlot = -1;
    }

    int32_t count = (int32_t)st.range(0, 8);
    table->count = count;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(2, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;

    if (dpid != 0 && count > 0 && st.range(0, 1) == 1) {
        // 50% chance to place matching dpid in a random valid slot
        int32_t matchIdx = (int32_t)st.range(0, count - 1);
        slots[matchIdx].dpid = dpid;
    } else {
        // ensure no accidental match
        for (int32_t i = 0; i < count; ++i) {
            if (slots[i].dpid == dpid) {
                slots[i].dpid = dpid + 1;
            }
        }
    }

    st.call<Fn>(table, dpidPtr);
}

// =========================================================================
// I69 chunk 1 (P121a/P121b/P121c, session 364): gates for the M121
// player-table / dispatcher functions landed in src/game/net_transport.cpp.
// NOT TESTABLE per STEP 1 (asm-checked instead): 0x00412b30, 0x00412da0,
// 0x00413210 - they reach the live packet dispatcher and the senders
// Net_SendFullPlayerTable_07 (0x0040d270) / Net_SendPlayerSlotFlags_05
// (0x0040d3a0), which need an active DirectPlay session.
// Every gate that touches the table CS uses the static-init mirror trick
// (memset 0 + LockCount -1): contention-free Enter/Leave keep the compared
// buffer deterministic (same as the 0x00412a40 gate above).
// =========================================================================

// CNetPacketDispatcher_FindHandlerObjectByOpcode (0x00412c80, thiscall
// ECX=self, RET 4): bNeedsRebuild = 0 path - binary search over the sorted
// entry table, returns the hit entry's pHandlerObj or NULL.
// ---- 135a rebuild-path fixtures (0x00412c80) ----
// With bNeedsRebuild != 0 the function runs the full refresh: destroy loop
// (0x00411060: scalar deleting destructor = PUSH 1, CALL [vtable+0x00] with
// ECX = handler, RET 4), qsort 0x00528530 with comparator 0x00407850,
// instantiate loop (0x00411000: CALL [entry+0x04] factory, ECX = 0, then the
// share-with-same-factory loop) and the hook-flag rescan (handler+0x08 ->
// disp+0x10, handler+0x0c -> disp+0x14, break when both set). The factories
// return FILE-STATIC handler objects, so every entry+0x08 pointer is side-
// invariant (same as the StTest_HandlerFactory1/2 pattern at the 0x00413360
// gate); the dtor stub only counts calls, returned via st.ret after the call.
// No CRT heap is touched on this path at all.
static int32_t g_dispDtorCalls;
static int32_t g_dispLastDtorFlag;

static void __attribute__((thiscall)) StTest_ScalarDeletingDtor(void *pThis, int32_t flag)
{
    (void)pThis;
    g_dispDtorCalls++;
    g_dispLastDtorFlag = flag;
}

struct StHandlerVtblSt {          // only +0x00 is ever called (0x0041108d..91)
    void (__attribute__((thiscall)) *ScalarDeletingDtor)(void *, int32_t);
    void *rest[3];
};
static StHandlerVtblSt g_stHandlerVtbl = { StTest_ScalarDeletingDtor, 0, 0, 0 };
static CNetPacketHandlerSt g_stHandler[4];

static void *__attribute__((thiscall)) StTest_FactoryH0(void *pSelf) { (void)pSelf; return &g_stHandler[0]; }
static void *__attribute__((thiscall)) StTest_FactoryH1(void *pSelf) { (void)pSelf; return &g_stHandler[1]; }
static void *__attribute__((thiscall)) StTest_FactoryH2(void *pSelf) { (void)pSelf; return &g_stHandler[2]; }
static void *__attribute__((thiscall)) StTest_FactoryH3(void *pSelf) { (void)pSelf; return &g_stHandler[3]; }
static void *const g_stFactories[4] = {
    (void *)&StTest_FactoryH0, (void *)&StTest_FactoryH1,
    (void *)&StTest_FactoryH2, (void *)&StTest_FactoryH3,
};

static CDynArraySt g_dispArrSt;           // pArray of the rebuild arms
static SNetHandlerEntrySt g_dispEntries[8];

RE_SELFTEST(0x00412c80, "CNetPacketDispatcher_FindHandlerObjectByOpcode", 300)
{
    typedef CNetPacketHandlerSt *(__attribute__((thiscall)) *FindFn)(CNetPacketDispatcherSt *, uint32_t);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    g_dispDtorCalls = 0;
    g_dispLastDtorFlag = 0;

    if (st.index % 3 == 0) {
        // clean search path (the pre-135a gate): no rebuild, random sorted table
        disp->pArray = NULL;
        disp->bNeedsRebuild = 0;
        int32_t count = (int32_t)st.range(0, 16);
        disp->nSortedCount = count;
        SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(1, 16 * sizeof(SNetHandlerEntrySt));
        st.fill(entries, 16 * sizeof(SNetHandlerEntrySt));
        disp->pSortedTable = entries;
        uint32_t op = (uint32_t)st.range(1, 10);
        for (int32_t i = 0; i < count; ++i) {
            entries[i].uWireOpcode = op;
            op += (uint32_t)st.range(1, 10);
        }
        uint32_t searchOp = (count > 0 && st.range(0, 1) != 0)
                              ? entries[(int32_t)st.range(0, count - 1)].uWireOpcode
                              : (uint32_t)st.range(0, 200);
        st.ret(st.call<FindFn>(disp, searchOp));
        return;
    }

    // rebuild arm: bNeedsRebuild = 1 -> refresh from pArray (NULL sometimes),
    // destroy + qsort + instantiate + rescan, then the same binary search.
    int32_t n = (int32_t)st.range(0, 4);
    bool arrNull = (st.range(0, 5) == 0);
    disp->bNeedsRebuild = 1;
    disp->bHasPreSendHooks = (int32_t)st.rand();      // cleared, then rescanned
    disp->bHasPostSendHooks = (int32_t)st.rand();
    disp->pSortedTable = NULL;                       // overwritten by the refresh
    disp->nSortedCount = (int32_t)st.rand();         // ditto
    disp->pArray = arrNull ? NULL : &g_dispArrSt;
    g_dispArrSt.pData  = g_dispEntries;
    g_dispArrSt.nCount = n;

    for (int i = 0; i < 4; i++) {
        g_stHandler[i].vtable = (CNetPacketHandlerVtblSt *)&g_stHandlerVtbl;
        g_stHandler[i].bHasUpdate = 0;
        g_stHandler[i].bHasPreSendHook = (int32_t)st.range(0, 1);
        g_stHandler[i].bHasOtherHook   = (int32_t)st.range(0, 1);
    }
    for (int i = 0; i < 8; i++) {
        int32_t f = (int32_t)st.range(0, 3);          // duplicate factories happen:
        g_dispEntries[i].pfnFactory = g_stFactories[f];   // share loops both ways
        g_dispEntries[i].uWireOpcode = (uint32_t)(st.range(1, 50)); // unsorted, dup-prone
        g_dispEntries[i].pHandlerObj = (st.range(0, 2) == 0)
                                          ? (void *)&g_stHandler[(int32_t)st.range(0, 3)]
                                          : NULL;
    }
    int32_t pick = (n > 0) ? (int32_t)st.range(0, n - 1) : 0;
    uint32_t searchOp = (n > 0 && st.range(0, 1) != 0)
                          ? g_dispEntries[pick].uWireOpcode
                          : (uint32_t)st.range(200, 300);   // outside: guaranteed miss
    CNetPacketHandlerSt *pHit = st.call<FindFn>(disp, searchOp);
    st.ret(pHit);                              // static handler address or NULL
    st.ret((uint32_t)g_dispDtorCalls);
    st.ret((uint32_t)g_dispLastDtorFlag);
}

// The 1998 player-table slot callbacks (M144-18) are FASTCALL, not thiscall:
// ECX = slot index and EDX = the slot RECORD whose +0x04 is the name argument,
// plus the stack args (pName, nFlag, pCtx) the CALLEE pops (the 1998 thunks end
// in RET 0xc at 0x0041d665 / 0x0041d685). EDX is load-bearing: the thunks the
// 1998 lobby registers at 0x0041c4c3-cd - 0x0041d650 (join) and 0x0041d670
// (leave) - PUSH flag, name, then PUSH EDX (0x0041d65a / 0x0041d67a) and
// PUSH ECX, and call the real handler 0x0041d280 / 0x0041d3a0 with this = pCtx
// and the stack args (nSlot, pSlot, name, flag). Every 1998 call site sets
// EDX = the record it takes the name from (0x004130eb in AddPlayer 0x00412f40;
// 0x00413661 / 0x004137aa / 0x0041383e / 0x004138bb in 0x004135c0) and the
// index in ECX right before the CALL (0x00413667 / 0x00413844 / 0x004138c1).
// This recorder is wired through the table's callback slots, so the ORIGINAL
// side runs it under the 1998 caller's register setup and the rebuilt side
// under ours: the record buffer (pCtx, an st.buf slot, zeroed per case) holds
// rec[0] = nSlot + 1 (0 = never called), rec[1] = nFlag,
// rec[2] = pName - (const char *)pSlot (4 when EDX is that record),
// rec[3] = the dpid read through pSlot (proves EDX points AT the record),
// rec[4] = call count.
static void __attribute__((fastcall)) StTest_PlayerSlotCb(int32_t nSlot,
        const uint8_t *pSlot, const char *pName, int32_t nFlag, void *pCtx)
{
    if (pCtx == NULL || pSlot == NULL) {
        return;
    }
    int32_t *rec = (int32_t *)pCtx;
    rec[0] = nSlot + 1;
    rec[1] = nFlag;
    rec[2] = (int32_t)(pName - (const char *)pSlot);
    rec[3] = (int32_t)*(const uint32_t *)pSlot;
    rec[4] += 1;
}

// CNetPlayerTable_AddPlayer (0x00412f40, thiscall ECX=self, RET 8): first
// free slot wins; dpid/name/count update in the compared buffers, the
// inline local-slot resolution and the mask globals are inputs/derived from
// the same mirror state. M144-18: the join callback (+0x1c) is ARMED on half
// the cases (it was hardcoded NULL, which hid the fastcall EDX half of the
// convention); half keeps NULL for the no-callback leg.
RE_SELFTEST(0x00412f40, "CNetPlayerTable_AddPlayer", 300)
{
    typedef int32_t (__attribute__((thiscall)) *AddFn)(NetPlayerTable *, const uint32_t *, const char *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    int32_t nSlots = (int32_t)st.range(1, 8);
    table->count = nSlots;                       // +0x10 loop bound
    table->unk_0c = (uint32_t)st.range(0, nSlots - 1); // +0x0c occupied count
    int32_t *cbRec = (int32_t *)st.buf(4, 5 * sizeof(int32_t));  // recorder sink
    table->cb[0] = cbRec;                        // +0x18 pCbCtx
    table->cb[1] = (st.range(0, 1) != 0)         // +0x1c join callback ARMED
                       ? (void *)&StTest_PlayerSlotCb : NULL;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;

    // half the runs get at least one free (dpid == 0) slot, half are full
    int32_t freeSlot = (int32_t)st.range(0, nSlots);
    if (freeSlot < nSlots) {
        slots[freeSlot].dpid = 0;
    }

    // 50% unresolved local slot (-1) vs resolved
    table->localSlot = (st.range(0, 1) == 0) ? -1 : (int32_t)st.range(0, nSlots - 1);
    table->localDpid = (st.range(0, 1) != 0) ? st.rand() : 0;

    uint32_t dpid = st.rand();
    char *name = (char *)st.buf(2, 24);
    st.fill(name, 24);
    name[(int32_t)st.range(0, 19)] = '\0';

    st.ret(st.call<AddFn>(table, &dpid, name));
}

// CNetPlayerTable_RemovePlayerByDPID (0x00413120, thiscall ECX=self, RET 4):
// search + zero + count decrement; the leave callback (+0x20) is armed on half
// the cases with StTest_PlayerSlotCb above (fastcall ECX = slot, EDX = the slot
// record; the 1998 site 0x004131a9.. sets EDX = the slot whose +0x04 it pushes
// as the name), and the local-slot mask AND path is exercised through the
// mirror state.

RE_SELFTEST(0x00413120, "CNetPlayerTable_RemovePlayerByDPID", 300)
{
    typedef int32_t (__attribute__((thiscall)) *T)(NetPlayerTable *, const uint32_t *);

    NetPlayerTable *self = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(self, sizeof(NetPlayerTable));
    memset(&self->cs, 0, sizeof(CRITICAL_SECTION));
    self->cs.LockCount = -1;

    int32_t nSlots = (int32_t)st.range(1, 8);
    self->count = nSlots;
    self->unk_0c = (uint32_t)st.range(1, nSlots);
    self->localSlot = ((int32_t)st.range(0, nSlots) - 1);

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    self->slots = slots;

    int32_t *cbRec = (int32_t *)st.buf(2, 5 * sizeof(int32_t));   // recorder sink
    self->cb[0] = cbRec;                         // +0x18 ctx
    self->cb[2] = (st.range(0, 1) != 0)          // +0x20 leave callback
                      ? (void *)&StTest_PlayerSlotCb : NULL;

    uint32_t *pDpid = (uint32_t *)st.buf(3, sizeof(uint32_t));
    if (st.range(0, 1) != 0) {
        *pDpid = slots[(int32_t)st.range(0, nSlots - 1)].dpid;   // present
    } else {
        *pDpid = st.rand();                                       // maybe absent
    }

    st.ret(st.call<T>(self, pDpid));
}

// CNetPlayerTable_NotifySessionLost (0x004131f0, thiscall ECX=self, bare
// RET, always 1): fires +0x24 with ECX = +0x18 when set; the counter buffer
// (compared) pins the call shape and both offsets.
static void __attribute__((thiscall)) StTest_SessionLostCb(void *pCtx)
{
    if (pCtx != NULL) {
        *(int32_t *)pCtx += 1;
    }
}

RE_SELFTEST(0x004131f0, "CNetPlayerTable_NotifySessionLost", 300)
{
    typedef int32_t (__attribute__((thiscall)) *T)(NetPlayerTable *);

    NetPlayerTable *self = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(self, sizeof(NetPlayerTable));

    int32_t *cbCounter = (int32_t *)st.buf(1, sizeof(int32_t));
    *cbCounter = 0;
    self->cb[0] = cbCounter;                     // +0x18 ctx
    self->cb[3] = (st.range(0, 1) != 0)          // +0x24 session-lost callback
                      ? (void *)&StTest_SessionLostCb : NULL;

    st.ret(st.call<T>(self));
}

// CNetPacketDispatcher_InstantiateAllHandlers (0x00413360, thiscall
// ECX=self, bare RET): NULL-handler entries get their factory called
// (ECX = 0, no stack args) and the created object is shared with every
// later same-factory entry; both the entry buffer and the dispatcher
// mirror are compared.
static void *__attribute__((thiscall)) StTest_HandlerFactory1(void *pSelf)
{
    static int s_obj1;
    (void)pSelf;
    return &s_obj1;
}

static void *__attribute__((thiscall)) StTest_HandlerFactory2(void *pSelf)
{
    static int s_obj2;
    (void)pSelf;
    return &s_obj2;
}

RE_SELFTEST(0x00413360, "CNetPacketDispatcher_InstantiateAllHandlers", 300)
{
    typedef void (__attribute__((thiscall)) *T)(CNetPacketDispatcherSt *);

    CNetPacketDispatcherSt *self = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(self, sizeof(CNetPacketDispatcherSt));

    int32_t nEntries = (int32_t)st.range(0, 4);
    self->nSortedCount = nEntries;

    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(1, 4 * sizeof(SNetHandlerEntrySt));
    st.fill(entries, 4 * sizeof(SNetHandlerEntrySt));
    self->pSortedTable = entries;

    for (int32_t i = 0; i < 4; ++i) {
        entries[i].uWireOpcode = (uint32_t)(i + 1);
        entries[i].pfnFactory = (st.range(0, 1) != 0)
                                    ? (void *)&StTest_HandlerFactory1
                                    : (void *)&StTest_HandlerFactory2;
        entries[i].pHandlerObj = (st.range(0, 1) != 0)
                                    ? (void *)(uintptr_t)(0x1000 + i * 0x10)
                                    : NULL;
    }

    st.call<T>(self);
}

// =========================================================================
// I69 chunk 2 (P121d-P121g, session 365): gates for the three testable fns
// of the chunk. The four "NOT TESTABLE (asm-checked instead)" verdicts of
// this chunk were all revisited in 136d (session 367): 0x004133d0,
// 0x00413460 and 0x00413900 now carry RE_SELFTESTs in the 136d block below
// (mock vtable / pinned-count recipes; the sender arms 0x0040d270/
// 0x0040d3a0/0x0040d320 stay unarmed), and 0x004141e0 is RE_SELFTEST_SKIP
// there (five fresh malloc pointers stored INTO the compared transport).
// =========================================================================


// CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks (0x004135c0, thiscall
// ECX=self, RET 0xc). FAST PATH (Argon audit OK) + this gate (P121e STEP 3,
// adapted to the NetPlayerTable/NetPlayerSlot mirrors above). Covers both
// branches: pNewSlots == NULL (announce all occupied old slots, join flag 0)
// and the diff walk (continue / leave 1-0 / join 1-0 per dpid+name compare,
// mask set/clear per localSlot). M144-18 armed join/leave callbacks (see the
// recorder above); a 1/4 arm keeps each NULL. The mask globals are randomized
// and compared as .data. Names are
// forced NUL-terminated so both sides' strcmp agree; +0x18 flag bytes stay
// random (never read here).
RE_SELFTEST(0x004135c0, "CNetPlayerTable_SyncPeerBitmasksAndFireCallbacks", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *, const NetPlayerSlot *, int32_t, uint32_t);

    g_5745b4 = st.rand();
    g_5745b8 = st.rand();
    g_5745bc = st.rand();

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));

    const int maxSlots = 8;
    NetPlayerSlot *oldSlots = (NetPlayerSlot *)st.buf(1, maxSlots * sizeof(NetPlayerSlot));
    st.fill(oldSlots, maxSlots * sizeof(NetPlayerSlot));
    NetPlayerSlot *newSlotsBuf = (NetPlayerSlot *)st.buf(2, maxSlots * sizeof(NetPlayerSlot));
    st.fill(newSlotsBuf, maxSlots * sizeof(NetPlayerSlot));
    for (int i = 0; i < maxSlots; i++) {
        oldSlots[i].name[st.range(0, 19)] = '\0';
        newSlotsBuf[i].name[st.range(0, 19)] = '\0';
        oldSlots[i].name[19] = '\0';
        newSlotsBuf[i].name[19] = '\0';
    }

    table->slots = oldSlots;
    table->count = (int32_t)st.range(0, maxSlots);      // +0x10 nMaxPlayers
    table->localSlot = (int32_t)st.range(0, maxSlots + 1) - 1;   // -1..maxSlots
    // M144-18: the join/leave callbacks are ARMED on 3/4 of the cases each
    // (they were hardcoded NULL, so none of the 0x00413669 / 0x00413740 /
    // 0x0041379b / 0x00413846 / 0x004138c3 call sites was ever exercised); the
    // recorder writes the ABI evidence into st.buf(3) through pCbCtx. The last
    // call of the walk wins in the record; rec[4] counts them.
    int32_t *cbRec = (int32_t *)st.buf(3, 5 * sizeof(int32_t));
    table->cb[0] = cbRec;                            // pCbCtx +0x18
    table->cb[1] = (st.range(0, 3) != 0)             // pfnJoin  +0x1c
                       ? (void *)&StTest_PlayerSlotCb : NULL;
    table->cb[2] = (st.range(0, 3) != 0)             // pfnLeave +0x20
                       ? (void *)&StTest_PlayerSlotCb : NULL;
    table->cb[3] = NULL;                             // pfnSessionLost +0x24

    // make a few indices identical (dpid only) to reach the strcmp path
    int idx = (int32_t)st.range(0, maxSlots - 1);
    if (st.range(0, 1) == 0) {
        newSlotsBuf[idx].dpid = oldSlots[idx].dpid;
    }

    const NetPlayerSlot *pNew = (st.range(0, 3) == 0) ? NULL : newSlotsBuf;
    int32_t newCount = (int32_t)st.range(0, maxSlots);

    st.call<Fn>(table, pNew, newCount, st.rand());
}

// CNetPacketDispatcher_InvokeAckHookSingle (0x00413ea0, thiscall ECX=self,
// RET 0x10) and InvokeAckHookBundle (0x00413f40, RET 0x10). FAST PATH +
// gates (P121g STEP 3, adapted to the CNetPacketDispatcherSt /
// SNetHandlerEntrySt / CNetPacketHandlerSt mirrors above). The binary search,
// the key/payload split (flag2 0/1, bit7 form) and the bundle walk (count
// word, per-record length word, negative count) are exercised. Entry tables
// are opcode-sorted ascending (the original's binary search assumption).
// M145-34 (this session): the handler's +0x0c gate (bHasOtherHook) used to be
// pinned 0 on every case, so the hook call itself never ran and the two
// dispatchers were a no-op whenever the search hit. Now arms 1..3 of each test
// give the handler a real vtable and let the recorder below see the call.
// The call block, read in asm THIS session (single 0x00413f0d..0x00413f2e,
// bundle 0x00413fd9..0x00413ffa - identical):
//   00413f0d TEST EAX / JZ skip                     (search miss)
//   00413f11 MOV ECX,[EAX+0x8]  ECX = entry+0x08 handler object
//   00413f14 MOV EAX,[ECX+0xc] / TEST / JZ skip     (handler bHasOtherHook)
//   00413f1f MOV EAX,[ECX]      EAX = handler vtable
//   00413f21..29 PUSH EBP(payload), EDI(key), EDX(arg3), arg2(pFlag2), arg1
//   00413f2e CALL [EAX+0x10]    ECX = handler (this); the caller NEVER cleans
//                               the 5 pushes (00413f31 pops only the saved
//                               registers, RET 0x10 = its own 4 stack args),
//                               so the hook must pop 5 -> RET 0x14. A
//                               __attribute__((thiscall)) free function is
//                               exactly that shape.
// The recorder stores every argument (pointers as offsets from the case's own
// buffers, so a payload-offset or arg-order bug shows as a wrong number) plus
// the ECX handler and a call count, into file statics compared by st.ret.
static uint32_t g_ackCalls, g_ackECXOff, g_ackArg1, g_ackKey, g_ackPayloadOff;
static uint32_t g_ackFlag2Off, g_ackArg3Off, g_ackFlag2Val, g_ackArg3Val;
static void *g_ackVtbl[8];                    // handler vtable (slot +0x10 set)
static void *StTest_AckUnused(void *p) { (void)p; return 0; }
static void __attribute__((thiscall)) StTest_AckHook(
        void *pHandler, uint32_t dwArg1, const int32_t *pFlag2, uint32_t *pArg3,
        uint32_t key, const uint8_t *pPayload)
{
    g_ackCalls++;
    g_ackECXOff     = (uint32_t)(uintptr_t)pHandler;   // base-subtracted below
    g_ackArg1       = dwArg1;
    g_ackKey        = key;
    g_ackPayloadOff = (uint32_t)(uintptr_t)pPayload;
    g_ackFlag2Off   = (uint32_t)(uintptr_t)pFlag2;
    g_ackArg3Off    = (uint32_t)(uintptr_t)pArg3;
    g_ackFlag2Val   = (uint32_t)*(const uint32_t *)pFlag2;
    g_ackArg3Val    = *pArg3;
}

// Publish one ack-hook case: vtable + handler gate per arm, and a forced
// search hit for the hook arms. `pBase` is the payload buffer of the case.
static void st_ackSetupArms(uint8_t *handler, int32_t arm, uint32_t keyWant,
                            const void *pBase)
{
    for (int i = 0; i < 8; i++) g_ackVtbl[i] = (void *)&StTest_AckUnused;
    g_ackVtbl[0x10 / 4] = (void *)&StTest_AckHook;
    *(void **)handler = g_ackVtbl;                 // handler vtable pointer
    *(uint32_t *)(handler + 0x0c) = (arm >= 2) ? (keyWant | 1u) : 0u;
    (void)pBase;
}

static void st_ackClearCapture(void)
{
    g_ackCalls = 0; g_ackECXOff = 0; g_ackArg1 = 0; g_ackKey = 0;
    g_ackPayloadOff = 0; g_ackFlag2Off = 0; g_ackArg3Off = 0;
    g_ackFlag2Val = 0; g_ackArg3Val = 0;
}

// `st` is the body's reference (selftest.h:95), so the helper takes it too.
static void st_ackPublishCapture(re_st_ctx &st, uint32_t handlerAddr,
                                 uint32_t flag2Addr, uint32_t arg3Addr,
                                 uint32_t baseAddr)
{
    st.ret(g_ackCalls);
    st.ret(g_ackECXOff - handlerAddr);       // 0 = ECX is the handler object
    st.ret(g_ackArg1);
    st.ret(g_ackKey);
    st.ret(g_ackPayloadOff - baseAddr);      // payload offset in the record
    st.ret(g_ackFlag2Off - flag2Addr);       // 0 = pFlag2 passed unchanged
    st.ret(g_ackArg3Off - arg3Addr);         // 0 = arg3 (NOT pFlag2) passed
    st.ret(g_ackFlag2Val);
    st.ret(g_ackArg3Val);
}

RE_SELFTEST(0x00413ea0, "CNetPacketDispatcher_InvokeAckHookSingle", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetPacketDispatcherSt *, uint32_t, const int32_t *, uint32_t *, const uint8_t *);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(1, 4 * sizeof(SNetHandlerEntrySt));
    uint8_t *handler = (uint8_t *)st.buf(2, 0x20);
    int32_t *pFlag2 = (int32_t *)st.buf(3, sizeof(int32_t));
    uint8_t *p4 = (uint8_t *)st.buf(4, 16);
    uint32_t *pArg3 = (uint32_t *)st.buf(5, sizeof(uint32_t));   // M145-34: a real
    // arg3, no longer pFlag2 (the review row: the same pointer twice hid an
    // argument-order bug in the rebuild's PostSendHook call).

    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    st.fill(entries, 4 * sizeof(SNetHandlerEntrySt));
    st.fill(handler, 0x20);

    // 0 miss / 1 hit + handler gate 0 / 2 hit + hook, flag2 pinned 0 /
    // 3 hit + hook, flag2 pinned 1 (bit7 form random)
    int32_t arm = (int32_t)(st.index % 4);
    int32_t count = (arm >= 1) ? (int32_t)st.range(1, 4) : (int32_t)st.range(0, 4);
    uint32_t base = st.range(10, 50);
    for (int32_t i = 0; i < 4; i++) {
        entries[i].uWireOpcode = base + (uint32_t)i * 10;
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = handler;
    }
    disp->pSortedTable = entries;
    disp->nSortedCount = count;

    *pFlag2 = (arm == 2) ? 0 : (arm == 3) ? 1 : (int32_t)st.range(0, 1);
    *pArg3 = st.rand() | 1u;
    st.fill(p4, 16);
    uint32_t keyWant = 0;
    if (count > 0 && (arm >= 1 || st.range(0, 1) != 0)) {   // force a search hit
        int32_t hit = (int32_t)st.range(0, count - 1);
        keyWant = entries[hit].uWireOpcode;
        if (*pFlag2 == 0) memcpy(p4, &keyWant, 4);
        else p4[0] = (uint8_t)((keyWant & 0x7fu) | (st.range(0, 1) ? 0x80u : 0u));
    }
    st_ackSetupArms(handler, arm, keyWant, p4);
    st_ackClearCapture();

    uint32_t a1 = st.rand() | 1u;
    st.call<Fn>(disp, a1, pFlag2, pArg3, p4);
    st_ackPublishCapture(st, (uint32_t)(uintptr_t)handler, (uint32_t)(uintptr_t)pFlag2,
                         (uint32_t)(uintptr_t)pArg3, (uint32_t)(uintptr_t)p4);
}

RE_SELFTEST(0x00413f40, "CNetPacketDispatcher_InvokeAckHookBundle", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetPacketDispatcherSt *, uint32_t, const int32_t *, uint32_t *, const uint8_t *);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(1, 4 * sizeof(SNetHandlerEntrySt));
    uint8_t *handler = (uint8_t *)st.buf(2, 0x20);
    int32_t *pFlag2 = (int32_t *)st.buf(3, sizeof(int32_t));
    uint8_t *bundle = (uint8_t *)st.buf(4, 64);
    uint32_t *pArg3 = (uint32_t *)st.buf(5, sizeof(uint32_t));   // M145-34: distinct

    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    st.fill(entries, 4 * sizeof(SNetHandlerEntrySt));
    st.fill(handler, 0x20);

    // M145-34: same arm ladder as the single test (0 = old random shape, gate 0;
    // 1 = forced hit, gate 0; 2 = hook runs, flag2 pinned 0; 3 = hook runs with
    // random flag2/hits). The 1998 per-record dispatch
    // 0x00413fd9..0x00413ffa (asm THIS session) is byte-for-byte the single's
    // call block, so the same recorder covers both; a divergence in the
    // AckHook_Dispatch refactor (review row "UNVERIFIED_CALLEE_BODY") now shows
    // as a wrong recorded key/payload offset.
    int32_t arm = (int32_t)(st.index % 4);
    int32_t count = (arm >= 1) ? (int32_t)st.range(1, 4) : (int32_t)st.range(0, 4);
    uint32_t base = st.range(10, 50);
    for (int32_t i = 0; i < 4; i++) {
        entries[i].uWireOpcode = base + (uint32_t)i * 10;
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = handler;
    }
    disp->pSortedTable = entries;
    disp->nSortedCount = count;

    *pFlag2 = (arm == 1) ? 0 : (arm == 2) ? 1 : (int32_t)st.range(0, 1);
    *pArg3 = st.rand() | 1u;
    st.fill(bundle, 64);

    int16_t nRecords = (int16_t)st.range(0, 3);
    if (arm >= 1) nRecords = (int16_t)st.range(1, 3);   // >= 1 record to reach the hook
    else if (st.range(0, 3) == 0) nRecords = (int16_t)-1;   // negative-count path
    *(int16_t *)(bundle + 1) = nRecords;
    uint32_t keyWant = 0;
    for (int32_t i = 0; i < (int32_t)(nRecords > 0 ? nRecords : 0); i++) {
        uint8_t *rec = bundle + 3 + i * 14;
        *(int16_t *)rec = 14;                            // record length word
        if (count > 0 && (arm >= 1 || st.range(0, 1) != 0)) {   // force a hit per record
            int32_t hit = (int32_t)st.range(0, count - 1);
            keyWant = entries[hit].uWireOpcode;
            if (*pFlag2 == 0) memcpy(rec + 2, &keyWant, 4);
            else rec[2] = (uint8_t)((keyWant & 0x7fu) | (st.range(0, 1) ? 0x80u : 0u));
        }
    }
    st_ackSetupArms(handler, arm, keyWant, bundle);
    st_ackClearCapture();

    uint32_t a1 = st.rand() | 1u;
    st.call<Fn>(disp, a1, pFlag2, pArg3, bundle);
    st_ackPublishCapture(st, (uint32_t)(uintptr_t)handler, (uint32_t)(uintptr_t)pFlag2,
                         (uint32_t)(uintptr_t)pArg3, (uint32_t)(uintptr_t)bundle);
}

// =========================================================================
// I69 chunk 4 (P121h/P121i, session 366): gates for the M121 transport
// queue purges 0x004143c0/0x00414480/0x00414570, the packet-heap block alloc
// 0x004148e0, the seq-id allocator 0x004149a0 and the reliable enqueue
// 0x00414b20. NOT TESTABLE: 0x00414a40 (fresh timeGetTime lands in the
// compared node deadline) - asm-checked instead. 0x004149a0 reuses the
// static-init CS trick (memset 0 + LockCount -1) and the idempotent mask
// globals exactly like the 0x00412a40 gate.
// =========================================================================

// mirror of src/game SNetRetryQueueNode (reliableRetryQueue node, 0x20)
struct SNetRetryQueueNodeSt {
    SNetRetryQueueNodeSt *pNext;           // +0x00
    SNetRetryQueueNodeSt *pPrev;           // +0x04
    int32_t               bIsDirectDPID;   // +0x08
    int32_t               nTarget;         // +0x0c
    uint32_t              dwNextRetryTick; // +0x10
    SNetPacketHeaderSt   *pPacketBlock;    // +0x14
    uint32_t              unk_18;          // +0x18
    int32_t               nRetryCount;     // +0x1c
};
static_assert(sizeof(SNetRetryQueueNodeSt) == 0x20, "SNetRetryQueueNodeSt mirror size");

// CNetTransport_ClearAllUnreliableQueues (0x004143c0, thiscall ECX=self,
// RET, returns 1). Queue 0 holds a 2-node chain or is empty; after the call
// every node is back on the +0x230 pool and the queues are empty (both
// compared via buffers). M145-34: arms 2/3 put a REAL packet block on a node,
// which the old test always pinned NULL - the release leg read in asm THIS
// session (0x004143c0 dump): 0041441d MOV EAX,[ESI+0x14] / TEST EAX,EBX / JZ
// 00414448; 00414424 DEC word [EAX+0x2] (the refcount); 0041442b CMP word
// [EAX+0x2],BX / JG 00414448 (still > 0 -> no free); 00414431 CMP EAX / JZ;
// 00414435 ADD EAX,-0x4 + 00414438 ADD ECX,0x30c + 0041443e PUSH EAX +
// 0041443f CALL 0x00410860 (heap ECX = transport+0x30c, RET 4 at 0x0041092f -
// callee pops); the head/tail relinks at 004143ea..0041441b. The block
// fixture is the proven recipe of the RemoveNode gate above
// (st_net_transport.cpp:243-261): pktBuf +0 holds the SNetPacketHeapNodeSt
// pointer the free reads at (block - 4), pPacketBlock = pktBuf + 4 and the
// refcount short at pPacketBlock + 2 - every pointer stays in st.buf memory,
// so the used/free-list relink the free performs lands in compared bytes.
// Arm 3 frees exactly ONE block (a 1-node queue): two releases in one case
// would walk the coalesce loop at 0x00410899.., which the 0x00410860 gate
// already covers on its own.
RE_SELFTEST(0x004143c0, "CNetTransport_ClearAllUnreliableQueues", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));

    SNetUnreliableQueueNodeSt *n1 = (SNetUnreliableQueueNodeSt *)st.buf(1, sizeof(SNetUnreliableQueueNodeSt));
    SNetUnreliableQueueNodeSt *n2 = (SNetUnreliableQueueNodeSt *)st.buf(2, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(n1, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(n2, sizeof(SNetUnreliableQueueNodeSt));
    n1->pPacketBlock = NULL;
    n2->pPacketBlock = NULL;

    int32_t arm = (int32_t)(st.index % 4);   // 0 empty queue, 1 chain no block,
                                            // 2 chain + refCount >= 2 (DEC only),
                                            // 3 one node + refCount <= 1 (free)
    n1->pPrev = NULL;
    n1->pNext = (arm == 3) ? NULL : n2;
    n2->pPrev = n1;
    n2->pNext = NULL;

    if (arm >= 2) {
        SNetPacketHeapNodeSt *heapNode = (SNetPacketHeapNodeSt *)st.buf(3, sizeof(SNetPacketHeapNodeSt));
        uint8_t *pktBuf = (uint8_t *)st.buf(4, 0x10);
        st.fill(heapNode, sizeof(SNetPacketHeapNodeSt));
        st.fill(pktBuf, 0x10);
        *(SNetPacketHeapNodeSt **)(uintptr_t)pktBuf = heapNode;   // block - 4
        SNetPacketHeaderSt *pHdr = (SNetPacketHeaderSt *)(pktBuf + 4);
        pHdr->nSize = (int16_t)st.range(1, 0x40);
        n1->pPacketBlock = pHdr;
        heapNode->pData = NULL;                    // coalesce fields never read
        heapNode->nSize = 0;                       // (free list starts empty)
        heapNode->pNext = NULL;
        heapNode->pPrev = NULL;
        pThis->packetHeap.pUsedBlocksHead = heapNode;
        pThis->packetHeap.pFreeBlocksHead = NULL;
        pHdr->nRefCount = (arm == 2) ? (int16_t)st.range(2, 10)
                                     : (int16_t)((int32_t)st.range(0, 3) - 2);
    }

    if (arm == 0) {
        pThis->unreliableQueues[0].pHead = NULL;
        pThis->unreliableQueues[0].pTail = NULL;
    } else if (arm == 3) {
        pThis->unreliableQueues[0].pHead = n1;
        pThis->unreliableQueues[0].pTail = n1;
    } else {
        pThis->unreliableQueues[0].pHead = n1;
        pThis->unreliableQueues[0].pTail = n2;
    }
    pThis->unreliableQueues[1].pHead = NULL;
    pThis->unreliableQueues[1].pTail = NULL;
    pThis->unreliableQueues[2].pHead = NULL;
    pThis->unreliableQueues[2].pTail = NULL;
    pThis->freeListUnreliableNodes.pFreeHead = NULL;

    // The post-call refcount (pktBuf + 6) and the heap head/tail live in
    // compared memory (st.buf 3/4 and the transport buffer), so no extra
    // st.ret is needed: a missed DEC, a wrong (block - 4) offset or a skipped
    // release shows up as a buffer difference.
    st.ret(st.call<Fn>(pThis));
}

// CNetTransport_RemoveUnreliablePacketsForTarget (0x00414480, thiscall
// ECX=self, stack {pKey}, RET 4). The pKey arg doubles as the initial unlink
// candidate (original quirk), so the gate makes it node-shaped: +0x00/+0x04
// (pNext/pPrev) and +0x14 (pPacketBlock) forced NULL. Queue 0 holds the one
// node n; its key pair is 0/0 (matches the +0/+4 read), the keyNode +8/+0xc
// pair (matches a +8/+0xc read), or random (no match -> the arg gets unlinked).
RE_SELFTEST(0x00414480, "CNetTransport_RemoveUnreliablePacketsForTarget", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetTransportSt *, const uint32_t *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));

    uint8_t *keyNode = (uint8_t *)st.buf(1, 0x18);
    st.fill(keyNode, 0x18);
    *(uint32_t *)(keyNode + 0x00) = 0;   // candidate unlink: pNext
    *(uint32_t *)(keyNode + 0x04) = 0;   // candidate unlink: pPrev
    *(uint32_t *)(keyNode + 0x14) = 0;   // release: pPacketBlock NULL

    SNetUnreliableQueueNodeSt *n = (SNetUnreliableQueueNodeSt *)st.buf(2, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(n, sizeof(SNetUnreliableQueueNodeSt));
    n->pPrev = NULL;
    n->pNext = NULL;
    n->pPacketBlock = NULL;

    switch (st.range(0, 3)) {
    case 0:
        n->bIsDirectDPID = 0; n->dwTarget = 0;                 // key read at +0x00
        break;
    case 1:
        n->bIsDirectDPID = *(int32_t *)(keyNode + 0x08);       // key read at +0x08
        n->dwTarget = *(uint32_t *)(keyNode + 0x0c);
        break;
    default:
        break;                                                 // no match
    }

    pThis->unreliableQueues[0].pHead = n;
    pThis->unreliableQueues[0].pTail = n;
    pThis->unreliableQueues[1].pHead = NULL;
    pThis->unreliableQueues[1].pTail = NULL;
    pThis->unreliableQueues[2].pHead = NULL;
    pThis->unreliableQueues[2].pTail = NULL;
    pThis->freeListUnreliableNodes.pFreeHead = NULL;

    st.call<Fn>(pThis, (const uint32_t *)keyNode);
}

// CNetTransport_RemoveReliablePacketsForTarget (0x00414570, thiscall
// ECX=self, stack {pKey}, RET 4; asm re-read THIS session 0x00414570..3f).
// Walks reliableRetryQueue (+0x260); a node matches when key[0]==[node+8]
// AND key[1]==[node+0xc] (the key[0]==0 SETZ arm 0x004145aa vs the
// key[0]!=0 arm 0x00414599..a8). Every match is unlinked INLINE in the
// same iteration (0x004145c3..ff): prev!=0 -> 0x004145ca (prev->next =
// next); prev==0 -> head store + next!=0 -> 0x004145dc (next->prev = 0);
// next!=0 -> 0x004145e5 (next->prev = prev); prev!=0 -> 0x004145fa
// (prev->next = 0) after the +0x264 tail store. Then DEC word [pPayload+2]
// (0x00414603) and if the refcount is <= 0 (0x0041460a CMP word,BP / JG)
// 0x00414610 CMP EAX,0 (always false: EAX was just reloaded non-NULL) and
// 0x00414614 ADD EAX,-4 + CALL 0x00410860 - whose ARG is a pointer to the
// node-pointer SLOT at pPayload-4 (0x0041086f derefs *ppBlockNode, so a
// zero slot = NULL node deref there): blk[0..3] must hold the address of
// a zeroed 0x10 SNetPacketHeapNodeSt (pData/nSize/pNext/pPrev) in the pkt
// buffer's tail. With the packetHeap zeroed the first free takes the
// "empty free list" arm (writes heap+0x10/+0x14 and the node's own
// pNext/pPrev); a second free in the same case walks it, sees
// nodeStart==curEnd==0 and coalesces (descriptor back to the zeroed
// freeListNodes pool). Finally the node is
// pushed to the +0x254 pool (0x00414623), which clobbers its +0x00 AFTER
// the walk already advanced (0x004145bd), so the scan keeps going.
// M135j: chain of 1..3 nodes, matched index 0..len-1 or no-match.
RE_SELFTEST(0x00414570, "CNetTransport_RemoveReliablePacketsForTarget", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetTransportSt *, const uint32_t *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));
    memset(&pThis->packetHeap, 0, sizeof(pThis->packetHeap));

    uint32_t *key = (uint32_t *)st.buf(1, 2 * sizeof(uint32_t));
    st.fill(key, 2 * sizeof(uint32_t));

    SNetRetryQueueNodeSt *nodes =
        (SNetRetryQueueNodeSt *)st.buf(2, 3 * sizeof(SNetRetryQueueNodeSt));
    memset(nodes, 0, 3 * sizeof(SNetRetryQueueNodeSt));
    uint8_t *pkt = (uint8_t *)st.buf(3, 3 * 0x18 + 3 * 0x10);   // tail = heap-node descriptors
    memset(pkt, 0, 3 * 0x18 + 3 * 0x10);

    int len = (int)st.range(1, 3);
    for (int i = 0; i < len; i++) {
        nodes[i].pNext = (i + 1 < len) ? &nodes[i + 1] : NULL;
        nodes[i].pPrev = (i > 0) ? &nodes[i - 1] : NULL;
        nodes[i].bIsDirectDPID =
            (st.range(0, 2) == 0) ? 0 : (int32_t)st.range(1, 3);  // both SETZ arms
        nodes[i].nTarget = (int32_t)st.range(1, 500);
        uint8_t *blk = pkt + i * 0x18;                  // heap node at blk,
        nodes[i].pPacketBlock = (st.range(0, 3) == 0)
                                    ? NULL : (SNetPacketHeaderSt *)(blk + 4); // payload
        if (nodes[i].pPacketBlock != NULL) {
            *(uint32_t *)blk = (uint32_t)(uintptr_t)             // node-pointer slot
                (pkt + 3 * 0x18 + i * 0x10);                     // (0x0041086f)
            *(int16_t *)(blk + 4) = (int16_t)st.range(2, 9);      // packet hdr size word
            *(int16_t *)(blk + 6) = (int16_t)st.range(1, 4);      // == 1: free runs
        }
    }

    int choice = (int)st.range(0, 3);                   // 0 = no-match (random key)
    if (choice != 0) {
        int m = (choice - 1) % len;                     // arm a match on node m
        key[0] = (uint32_t)nodes[m].bIsDirectDPID;
        key[1] = nodes[m].nTarget;
    }

    pThis->reliableRetryQueue.pHead = (SNetUnreliableQueueNodeSt *)&nodes[0];
    pThis->reliableRetryQueue.pTail = (SNetUnreliableQueueNodeSt *)&nodes[len - 1];
    pThis->freeListReliableNodes.pFreeHead = NULL;

    st.call<Fn>(pThis, key);
}

// CNetPacketHeap_AllocBlock (0x004148e0, thiscall ECX=heap, stack {size},
// RET 4). Free-list cases: empty (NULL return), block larger than need (cut),
// block exactly need (consume: unlink + 0x00419cb0 dtor flag 0 + pool push),
// and a walk (first node too small, second fits). The heap-node pool always
// holds one descriptor so 0x00415780 never carves a new block.
RE_SELFTEST(0x004148e0, "CNetPacketHeap_AllocBlock", 300)
{
    typedef uint8_t *(__attribute__((thiscall)) *Fn)(CNetPacketHeapSt *, uint32_t);

    CNetPacketHeapSt *heap = (CNetPacketHeapSt *)st.buf(0, sizeof(CNetPacketHeapSt));
    st.fill(heap, sizeof(CNetPacketHeapSt));
    heap->freeListNodes.pBlockArray = NULL;
    heap->freeListNodes.nBlockCount = 0;

    SNetPacketHeapNodeSt *desc = (SNetPacketHeapNodeSt *)st.buf(1, sizeof(SNetPacketHeapNodeSt));
    st.fill(desc, sizeof(SNetPacketHeapNodeSt));
    *(void **)desc = NULL;                       // pool pop -> empty after
    heap->freeListNodes.pFreeHead = desc;

    SNetPacketHeapNodeSt *f1 = (SNetPacketHeapNodeSt *)st.buf(2, sizeof(SNetPacketHeapNodeSt));
    SNetPacketHeapNodeSt *f2 = (SNetPacketHeapNodeSt *)st.buf(3, sizeof(SNetPacketHeapNodeSt));
    st.fill(f1, sizeof(SNetPacketHeapNodeSt));
    st.fill(f2, sizeof(SNetPacketHeapNodeSt));
    uint8_t *raw1 = (uint8_t *)st.buf(4, 256);
    uint8_t *raw2 = (uint8_t *)st.buf(5, 256);
    st.fill(raw1, 256);
    st.fill(raw2, 256);

    uint32_t size = st.range(8, 64);
    uint32_t need = size + 4;

    switch (st.range(0, 4)) {
    case 0:
        heap->pFreeBlocksHead = NULL;
        break;
    case 1:
        f1->pData = raw1; f1->nSize = 128;
        f1->pPrev = NULL; f1->pNext = NULL;
        heap->pFreeBlocksHead = f1;
        break;
    case 2:
        f1->pData = raw1; f1->nSize = need;      // exact consume path
        f1->pPrev = NULL; f1->pNext = NULL;
        heap->pFreeBlocksHead = f1;
        break;
    default:
        f1->pData = raw1; f1->nSize = 2;         // too small: walk on
        f1->pPrev = NULL; f1->pNext = f2;
        f2->pPrev = f1; f2->pNext = NULL;
        f2->pData = raw2; f2->nSize = 200;
        heap->pFreeBlocksHead = f1;
        break;
    }
    heap->pUsedBlocksHead = NULL;

    st.ret(st.call<Fn>(heap, size));
}

// CNetTransport_AllocateNextReliableSeqId (0x004149a0, thiscall ECX=self,
// RET). Slot +0x30 >= 0 skips the search; else dpid matches a slot so the
// search hits (never miss: the counter write at +0x4c would index -1). Mask
// globals 0x005745b4/b8/bc get an idempotent AND with g_dwSlotBitMaskTable_
// 5423b8[idx]; the +0x4c counter array (pNetIdCounters view) is a st.buf.
RE_SELFTEST(0x004149a0, "CNetTransport_AllocateNextReliableSeqId", 300)
{
    typedef uint32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)pThis + 0x04);
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    // mirror "count" (+0x10) = transport +0x14 = the 0x004149bd scan bound
    // (repo CNetPlayerTable::nMaxPlayers); mirror "maxPlayers" is transport
    // +0x18 = nRequestedMax (NOT read by 0x004149a0). A random bound here
    // made the first case search 0 slots and hit counters[-1] - the exact
    // FAIL that justifies the bound being forced.
    table->count = 8;

    uint32_t *counters = (uint32_t *)st.buf(2, 8 * sizeof(uint32_t));
    for (int32_t i = 0; i < 8; i++) {
        counters[i] = st.range(0, 1000);
    }
    *(uint32_t **)((uint8_t *)pThis + 0x4c) = counters;   // mpsetup.h pNetIdCounters view

    if (st.range(0, 2) == 0) {
        table->localSlot = (int32_t)st.range(0, 7);       // resolved already
    } else {
        table->localSlot = -1;
        int32_t hit = (int32_t)st.range(0, 7);
        if (slots[hit].dpid == 0) slots[hit].dpid = st.rand() | 1u;
        table->localDpid = slots[hit].dpid;               // search hits at >= 0
    }

    st.ret(st.call<Fn>(pThis));
}

// CNetTransport_EnqueueReliablePacketNode (0x00414b20, thiscall ECX=self,
// stack {pPair, seq, pPacket}, RET 0xc). Pool has one node (no grow through
// 0x00415a60); queue empty or one existing tail node; refcount INC lands in
// the compared packet buffer.
RE_SELFTEST(0x00414b20, "CNetTransport_EnqueueReliablePacketNode", 300)
{
    typedef SNetRetryQueueNodeSt *(__attribute__((thiscall)) *Fn)(CNetTransportSt *, const uint32_t *, uint32_t, uint8_t *);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));
    pThis->freeListReliableNodes.nBlockCount = 0;

    SNetRetryQueueNodeSt *node = (SNetRetryQueueNodeSt *)st.buf(1, sizeof(SNetRetryQueueNodeSt));
    st.fill(node, sizeof(SNetRetryQueueNodeSt));
    node->pNext = NULL;
    pThis->freeListReliableNodes.pFreeHead = node;

    SNetRetryQueueNodeSt *existing = (SNetRetryQueueNodeSt *)st.buf(2, sizeof(SNetRetryQueueNodeSt));
    st.fill(existing, sizeof(SNetRetryQueueNodeSt));
    existing->pNext = NULL;
    existing->pPrev = NULL;
    if (st.range(0, 1)) {
        pThis->reliableRetryQueue.pHead = (SNetUnreliableQueueNodeSt *)existing;
        pThis->reliableRetryQueue.pTail = (SNetUnreliableQueueNodeSt *)existing;
    } else {
        pThis->reliableRetryQueue.pHead = NULL;
        pThis->reliableRetryQueue.pTail = NULL;
    }

    uint32_t *pair = (uint32_t *)st.buf(3, 2 * sizeof(uint32_t));
    pair[0] = st.rand();
    pair[1] = st.rand();
    if (st.range(0, 4) == 0) {
        pair[0] = 0;
        pair[1] = 0;
    }

    uint8_t *pkt = (uint8_t *)st.buf(4, 16);
    st.fill(pkt, 16);

    uint32_t seq = st.rand();

    SNetRetryQueueNodeSt *ret = st.call<Fn>(pThis, pair, seq, pkt);
    st.ret(ret);
}

// mirror of src/game SCoalesceSendBuffer (0x20) for the 0x00414df0 gate
struct SCoalesceSendBufferSt {
    void    *pBuffer;         // +0x00
    uint8_t *pBundleHdr;      // +0x04 (SIGNED packet-count word at [hdr+1])
    uint32_t nCapacity;       // +0x08
    int32_t  nOffset;         // +0x0c
    int32_t  nRemaining;      // +0x10
    int32_t  nFlushThreshold; // +0x14
    int32_t  nPendingFails;   // +0x18
    uint32_t dwDeadlineTick;  // +0x1c
};
static_assert(sizeof(SCoalesceSendBufferSt) == 0x20, "SCoalesceSendBufferSt mirror size");

// CNetTransport_FlushPendingAckBatchForPlayer (0x00414df0, thiscall ECX=self,
// stack {nPlayerSlot}, RET 4). Testable because no path here reaches
// CNetTransport_DirectPlaySendRaw: every slots[i].dpid is forced 0, so the
// INLINED DPID read (0x00414fb5..bc, CS at +0x34) and the 0x00411f80 call in the
// count==1 path both report "no DPID" -> sent = 1 with no send; and slot -1 (the
// broadcast buffer coalesceBuffers[0]) is only selected when coalescing is ON -
// with coalescing OFF the original would CALL 0x00411b60 with dpid 0 at 0x00414fe2,
// a real DirectPlay send. The wire-opcode globals are pinned to buffer 2 so the
// count==1 path never reaches 0x00407520 (CRT heap).
// Compared buffers: 0 = the transport (ack record at +0x324+slot*0x43 and the
// coalesce descriptor), 1 = player slots, 2 = wire opcode table, 3 = coalesce
// data, 4 = bundle header. nCase 0/1/2+ covers count==0 (no-op), count==1
// (single-ack opcode) and count>=2 (batch buffer); nRemaining spans both sides
// of the <7 (0x00414e79) and payload+2 (0x00414f54) room gates.
RE_SELFTEST(0x00414df0, "CNetTransport_FlushPendingAckBatchForPlayer", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetTransportSt *, int32_t);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)pThis + 0x04);
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;                        // static-init CS (the 0x004149a0 gate idiom)
    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 8;                                // +0x14: the 0x00411f80 bound
    for (int32_t i = 0; i < 8; i++) {
        slots[i].dpid = 0;                           // never a real send
    }

    uint8_t *wire = (uint8_t *)st.buf(2, 32);
    st.fill(wire, 32);
    g_abyWireOpcodeTable_573d3c = wire;                       // byte [3] read at 0x00414e3f
    g_bNetOpcodeTableInit_573d38 = 1;                 // keeps 0x00407520 out

    int32_t bCoalesce = (st.range(0, 2) == 0) ? 1 : 0;
    pThis->bCoalesceEnabled = bCoalesce;             // +0x268
    int32_t nSlot;
    if (bCoalesce != 0) {
        nSlot = (st.range(0, 4) == 0) ? -1 : (int32_t)st.range(0, 4);
    } else {
        nSlot = (int32_t)st.range(0, 4);             // 0..3 only (see the note above)
    }

    // the ack record: (slot+12)*0x43 = +0x324 + slot*0x43; for slot -1 that lands
    // at +0x2e1, inside coalesceBuffers[4] - the original computes the same address.
    uint8_t *pRec = (uint8_t *)pThis + 0x324 + nSlot * 0x43;
    pRec[0] = (uint8_t)st.range(1, 0x20);            // wire opcode byte (byte 0 of a batch)
    int32_t nCase = (int32_t)st.range(0, 4);
    int16_t nCount = (nCase == 0) ? 0 : (nCase == 1) ? 1 : (int16_t)st.range(2, 16);
    *(int16_t *)(pRec + 1) = nCount;                 // signed count word (0x00414e0d)
    for (int32_t i = 0; i < 16; i++) {
        *(uint32_t *)(pRec + 3 + i * 4) = st.rand();
    }

    int32_t nBufIdx = (nSlot == -1) ? 0 : (1 + nSlot);   // 0x00414e5f/67 (0x00414f3a/42)
    SCoalesceSendBufferSt *pBuf =
        (SCoalesceSendBufferSt *)((uint8_t *)pThis + 0x26c + nBufIdx * 0x20);
    st.fill(pBuf, sizeof(SCoalesceSendBufferSt));
    uint8_t *pCo = (uint8_t *)st.buf(3, 0x100);
    st.fill(pCo, 0x100);
    uint8_t *pHdr = (uint8_t *)st.buf(4, 8);
    st.fill(pHdr, 8);
    pBuf->pBuffer = pCo;
    pBuf->pBundleHdr = pHdr;
    pBuf->nOffset = (int32_t)st.range(0, 0x60);
    pBuf->nRemaining = (int32_t)st.range(0, 0x90);

    st.call<Fn>(pThis, nSlot);
}

// ============================================================================
// I70 (M122) chunk 1, P122a_prep STEP 3. Mirrors of the src/game/net_transport.cpp
// types used by these gates (same layouts, selftest TU only). The "NOT
// TESTABLE per STEP 1" list below was REVERSED in 136d (session 367):
// 0x00415720, 0x00415fa0, 0x00415fd0, 0x00416160 and 0x00416200 all carry
// RE_SELFTESTs in the 136d block at the end of this file (derived
// comparisons for the heap ones, mock vtables for the COM ones, the real
// system DirectPlay for the two enum/create sites, miss-only strcmp arms for
// 0x00416200). Only the 0x00416160 SUCCESS tail (QI result into lobby+0x04)
// and the 0x00416200 match arm (tail CALL 0x00416160) remain uncovered.
// ============================================================================

struct CDynArrayMi {            // containers.h CDynArray (0x18)
    void    *pData;             // +0x00
    int32_t  nCount;            // +0x04
    int32_t  nElemSize;         // +0x08
    int32_t  nCapacity;         // +0x0c
    int32_t  nGrowBy;           // +0x10
    int32_t  bZeroInit;         // +0x14
};

struct CHashNodeMi {            // containers.h SHashNode (0x0c)
    uint32_t     key;
    uint32_t     value;
    CHashNodeMi *pNext;
};

struct CHashTableMi {           // containers.h CHashTable (0x0c)
    uint32_t      nBuckets;
    CHashNodeMi **ppBuckets;
    uint32_t      mask;
};

struct CHashIterMi {            // net_transport.cpp SHashTableIterator (0x08)
    int32_t      nBucketIndex;
    CHashNodeMi *pCurrentNode;
};

struct CRetryNodeMi {           // net_transport.cpp SNetRetryQueueNode (0x20)
    CRetryNodeMi *pNext;
    uint32_t      unk_04;
    uint32_t      unk_08;
    uint32_t      unk_0c;
    uint32_t      unk_10;
    void         *pPacketBlock;
    uint32_t      unk_18;       // M122 "seq"
    uint32_t      unk_1c;
};

struct DPProviderRecMi {        // net_transport.cpp DPProviderRec (0x50)
    uint32_t unk_00[4];
    char     name[0x40];
};

struct CDirectPlayLobbyMi {     // net_transport.cpp CDirectPlayLobby (0x14)
    void *vtbl;
    void *pDP;
    void *unk_08;
    void *unk_0c;
    void *unk_10;
};

// 0x00415230: CNetTransport_CountPendingReliablePackets (thiscall ECX=self,
// RET 4): counts the +0x260 reliableRetryQueue chain; seq==0 counts all nodes.
RE_SELFTEST(0x00415230, "CNetTransport_CountPendingReliablePackets", 300)
{
    typedef int (__attribute__((thiscall)) *CountPending_t)(void *, uint32_t);
    uint8_t *trans = (uint8_t *)st.buf(0, 0x300);   // CNetTransport is 0x454; only +0x260 is read
    st.fill(trans, 0x300);
    CRetryNodeMi *nodes = (CRetryNodeMi *)st.buf(1, 4 * sizeof(CRetryNodeMi));
    st.fill(nodes, 4 * sizeof(CRetryNodeMi));

    int count = (int)st.range(0, 3);
    if (count == 0) {
        *(uint32_t *)(trans + 0x260) = 0;
    } else {
        *(CRetryNodeMi **)(trans + 0x260) = &nodes[0];
        for (int i = 0; i < count - 1; i++) {
            nodes[i].pNext = &nodes[i + 1];
        }
        nodes[count - 1].pNext = NULL;
    }
    for (int i = 0; i < count; i++) {
        nodes[i].unk_18 = (uint32_t)st.range(1, 3);
    }

    uint32_t searchSeq = (uint32_t)st.range(0, 3);
    st.ret(st.call<CountPending_t>(trans, searchSeq));
}

// 0x004156b0: CHashTable_RemoveNodeByKey (thiscall ECX=table, RET 4): unlink
// by key from bucket key&mask (mask 0: key%nBuckets); 1 removed, else 0.
RE_SELFTEST(0x004156b0, "CHashTable_RemoveNodeByKey", 300)
{
    typedef int32_t (__attribute__((thiscall)) *RemoveKey_t)(CHashTableMi *, uint32_t);
    CHashTableMi *tbl = (CHashTableMi *)st.buf(0, sizeof(CHashTableMi));
    CHashNodeMi **buckets = (CHashNodeMi **)st.buf(1, 4 * sizeof(CHashNodeMi *));
    CHashNodeMi *nodes = (CHashNodeMi *)st.buf(2, 4 * sizeof(CHashNodeMi));
    st.fill(tbl, sizeof(CHashTableMi));
    st.fill(buckets, 4 * sizeof(CHashNodeMi *));
    st.fill(nodes, 4 * sizeof(CHashNodeMi));

    tbl->mask = st.range(0, 1) ? 3 : 0;
    tbl->nBuckets = 4;
    tbl->ppBuckets = buckets;
    for (int i = 0; i < 4; i++) {
        buckets[i] = NULL;
    }

    // all keys (i*4+1) hash to bucket 1 under both mask 3 and %4 - one chain
    int nodeCount = (int)st.range(0, 3);
    for (int i = 0; i < nodeCount; i++) {
        nodes[i].key = (uint32_t)(i * 4 + 1);
        nodes[i].value = st.rand();
        nodes[i].pNext = (i + 1 < nodeCount) ? &nodes[i + 1] : NULL;
    }
    buckets[1] = (nodeCount > 0) ? &nodes[0] : NULL;

    uint32_t testKey = (uint32_t)(st.range(0, 3) * 4 + 1);
    st.ret(st.call<RemoveKey_t>(tbl, testKey));
}

// 0x00415740: CHashTable_Iterator_Next (thiscall ECX=table, RET 4): node->pNext,
// else scan bucket indices forward to nBuckets-1; returns the current node.
RE_SELFTEST(0x00415740, "CHashTable_Iterator_Next", 300)
{
    typedef CHashNodeMi *(__attribute__((thiscall)) *IterNext_t)(CHashTableMi *, CHashIterMi *);
    CHashTableMi *tbl = (CHashTableMi *)st.buf(0, sizeof(CHashTableMi));
    CHashIterMi *it = (CHashIterMi *)st.buf(1, sizeof(CHashIterMi));
    CHashNodeMi **buckets = (CHashNodeMi **)st.buf(2, 4 * sizeof(CHashNodeMi *));
    CHashNodeMi *nodes = (CHashNodeMi *)st.buf(3, 4 * sizeof(CHashNodeMi));
    st.fill(tbl, sizeof(CHashTableMi));
    st.fill(it, sizeof(CHashIterMi));
    st.fill(buckets, 4 * sizeof(CHashNodeMi *));
    st.fill(nodes, 4 * sizeof(CHashNodeMi));

    tbl->nBuckets = 4;
    tbl->ppBuckets = buckets;
    tbl->mask = 0;
    for (int i = 0; i < 4; i++) {
        buckets[i] = NULL;
    }

    nodes[0].pNext = &nodes[1];
    nodes[0].key = 1;
    nodes[1].pNext = NULL;
    nodes[1].key = 2;
    nodes[2].pNext = NULL;
    nodes[2].key = 3;

    buckets[1] = &nodes[0];
    buckets[3] = &nodes[2];

    int state = (int)st.range(0, 4);
    if (state == 0) {
        it->nBucketIndex = -1;
        it->pCurrentNode = NULL;
    } else if (state == 1) {
        it->nBucketIndex = 1;
        it->pCurrentNode = &nodes[0];
    } else if (state == 2) {
        it->nBucketIndex = 1;
        it->pCurrentNode = &nodes[1];
    } else if (state == 3) {
        it->nBucketIndex = 3;
        it->pCurrentNode = &nodes[2];
    } else {
        it->nBucketIndex = 3;
        it->pCurrentNode = NULL;
    }

    st.ret(st.call<IterNext_t>(tbl, it));
}

// 0x00415f70: CDirectPlayLobby_Ctor (thiscall ECX=self, RET 0xC): vtable,
// pDP = NULL, args at +8/+0xc/+0x10, returns this.
RE_SELFTEST(0x00415f70, "CDirectPlayLobby_Ctor", 300)
{
    typedef CDirectPlayLobbyMi *(__attribute__((thiscall)) *LobbyCtor_t)(CDirectPlayLobbyMi *, void *, void *, void *);
    CDirectPlayLobbyMi *lobby = (CDirectPlayLobbyMi *)st.buf(0, sizeof(CDirectPlayLobbyMi));
    st.fill(lobby, sizeof(CDirectPlayLobbyMi));

    void *a1 = (void *)(uintptr_t)st.rand();
    void *a2 = (void *)(uintptr_t)st.rand();
    void *a3 = (void *)(uintptr_t)st.rand();

    st.ret(st.call<LobbyCtor_t>(lobby, a1, a2, a3));
}

// 0x00416060: CDynArray_GetCountSafe (stdcall arr, RET 4): nCount, 0 if NULL.
RE_SELFTEST(0x00416060, "CDynArray_GetCountSafe", 300)
{
    typedef int32_t (__stdcall *GetCountSafe_t)(CDynArrayMi *);
    CDynArrayMi *arr = (CDynArrayMi *)st.buf(0, sizeof(CDynArrayMi));
    st.fill(arr, sizeof(CDynArrayMi));

    arr->nCount = (int32_t)st.range(0, 100);
    if (st.range(0, 1)) {
        st.ret(st.call<GetCountSafe_t>(arr));
    } else {
        st.ret(st.call<GetCountSafe_t>((CDynArrayMi *)NULL));
    }
}

// 0x00416080: DPProviderArray_CopyByIndex (stdcall, RET 0xC): index<0 -> last
// element (unchecked), 0<=index<nCount -> that record (0x14 dwords to out), else 0.
RE_SELFTEST(0x00416080, "DPProviderArray_CopyByIndex", 300)
{
    typedef int32_t (__stdcall *CopyByIndex_t)(CDynArrayMi *, int32_t, DPProviderRecMi *);
    CDynArrayMi *arr = (CDynArrayMi *)st.buf(0, sizeof(CDynArrayMi));
    DPProviderRecMi *items = (DPProviderRecMi *)st.buf(1, 4 * sizeof(DPProviderRecMi));
    DPProviderRecMi *out = (DPProviderRecMi *)st.buf(2, sizeof(DPProviderRecMi));
    st.fill(arr, sizeof(CDynArrayMi));
    st.fill(items, 4 * sizeof(DPProviderRecMi));
    st.fill(out, sizeof(DPProviderRecMi));

    arr->pData = items;
    arr->nCount = 3;
    arr->nElemSize = sizeof(DPProviderRecMi);

    int32_t idx = (int32_t)st.range(0, 5) - 1;
    CDynArrayMi *pArr = (st.range(0, 5) == 0) ? NULL : arr;
    st.ret(st.call<CopyByIndex_t>(pArr, idx, out));
}

// 0x004160d0: DPProviderArray_FindByName (stdcall, RET 0xC): first case-
// insensitive name match at +0x10 -> copy 0x14 dwords to out, 1; else 0.
RE_SELFTEST(0x004160d0, "DPProviderArray_FindByName", 300)
{
    typedef int32_t (__stdcall *FindByName_t)(CDynArrayMi *, const char *, DPProviderRecMi *);
    CDynArrayMi *arr = (CDynArrayMi *)st.buf(0, sizeof(CDynArrayMi));
    DPProviderRecMi *items = (DPProviderRecMi *)st.buf(1, 4 * sizeof(DPProviderRecMi));
    char *name = (char *)st.buf(2, 0x40);
    DPProviderRecMi *out = (DPProviderRecMi *)st.buf(3, sizeof(DPProviderRecMi));
    st.fill(arr, sizeof(CDynArrayMi));
    st.fill(items, 4 * sizeof(DPProviderRecMi));
    st.fill(name, 0x40);
    st.fill(out, sizeof(DPProviderRecMi));

    arr->pData = items;
    arr->nCount = 3;
    arr->nElemSize = sizeof(DPProviderRecMi);

    strcpy(items[0].name, "IPX Connection");
    strcpy(items[1].name, "TCP/IP Connection");
    strcpy(items[2].name, "Modem Connection");

    const char *names[] = {
        "IPX Connection",
        "tcp/ip connection",
        "Modem Connection",
        "Serial Connection"
    };
    const char *chosen = names[st.range(0, 3)];
    size_t len = strlen(chosen);
    memcpy(name, chosen, len + 1);

    CDynArrayMi *pArr = (st.range(0, 5) == 0) ? NULL : arr;
    st.ret(st.call<FindByName_t>(pArr, name, out));
}

// ===========================================================================
// I70 chunk 3 (M122b_reply.txt P122c, session 371): gates for
// Net_PoolAlloc16 0x00415780, ProcessReceivedAck 0x00415520 and
// CheckDuplicateAndQueueAck 0x00415260. 0x00415010 SendPacketToDPID has NO
// gate: every path ends in ServiceSendQueuesAndTimeouts 0x00414bf0 (the
// DirectPlay send machinery), same reason 0x00414650/0x00414bf0 are not
// gated; it was read IN FULL in decomp/strat_all.asm instead.
// ===========================================================================

// Net_PoolAlloc16 (0x00415780, thiscall ECX=pool, bare RET). Free-list pop
// (chain 1..3 nodes in a compared buffer) and the empty+nBlockCount==0 NULL
// case. The GROW path calls CRT_malloc 0x005230f0 - no CRT heap in this
// harness (precedent: 0x00415720 SKIPPED for exactly that) - so nBlockCount
// is always 0 here and the block-desc/CDynArray insert is audit-covered
// instead. FAST PATH (audit OK) + this gate.
// ---- 135a grow-path fixtures (0x00415780, 0x004158f0) ----
// SmartHeap self-initializes lazily (0x005230f0: DAT_0056f934 == 0 ->
// FUN_00523440 creates it), so the GROW arms DO run in the selftest process.
// But the harness re-zeroes .data/.bss before every run (3-4 per case), which
// drops the SmartHeap handle: each run gets a NEW arena, so chunk addresses
// differ between the two sides. The grow fixtures therefore live in file-scope
// statics (the g_dupNodes precedent below): a heap pointer stored into the
// pool or the owned-blocks array is never compared, and st.ret() checks
// DERIVED values (node == chunk, link steps, counts, pool back-pointer).
// The dead `nCount - idx > 0` memmove guard (0x00415831 EAX=[EBX+0x4]-EBP,
// idx was that same nCount at 0x004157c8) is unreachable by construction; the
// negative-nBlockCount threading skip (JLE 0x004158af) needs a >4 GB malloc to
// succeed and is unreachable too. Everything else is driven.
static CFreeListPoolSt g_poolGrow16;          // 0x00415780 grow arms
static CDynArraySt     g_blkArr16;            // its pBlockArray target
static uint8_t         g_blkBuf16[8 * 0x0c];  // backing store, count<cap arm

RE_SELFTEST(0x00415780, "Net_PoolAlloc16", 300)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CFreeListPoolSt *);

    // index%6: 0..3 pop/empty cases on st.buf fixtures (compared, as before),
    //          4 grow with count<capacity (no realloc),
    //          5 grow with count==capacity -> realloc(NULL,...), bZeroInit
    //            alternating; every third one keeps pBlockArray NULL (chunk
    //            leaks, returns NULL).
    int32_t arm = (int32_t)(st.index % 6);

    if (arm <= 3) {
        CFreeListPoolSt *pool = (CFreeListPoolSt *)st.buf(0, sizeof(CFreeListPoolSt));
        st.fill(pool, sizeof(CFreeListPoolSt));

        uint8_t *nodes = (uint8_t *)st.buf(1, 4 * 0x10);
        st.fill(nodes, 4 * 0x10);

        int32_t chainLen = (int32_t)st.range(0, 3);      // 0 = empty pool -> NULL
        for (int32_t i = 0; i < 4; i++) {
            *(void **)(nodes + i * 0x10) =
                (i + 1 < chainLen) ? (void *)(nodes + (i + 1) * 0x10) : NULL;
        }
        pool->pFreeHead = (chainLen > 0) ? (void *)nodes : NULL;
        pool->nBlockCount = 0;                           // no grow on these arms
        pool->pBlockArray = NULL;

        st.ret(st.call<Fn>(pool));
        return;
    }

    int32_t nGrow = (int32_t)st.range(1, 4);             // threading loop 1..4 slots
    bool useNullArray = (arm == 5 && (st.index / 6) % 3 == 2);
    bool reallocArm   = (arm == 5 && !useNullArray);

    g_poolGrow16.pFreeHead   = NULL;                     // free list empty -> grow
    g_poolGrow16.nBlockCount = nGrow;
    g_poolGrow16.pBlockArray = useNullArray ? NULL : &g_blkArr16;

    g_blkArr16.nElemSize = 0x0c;                         // {chunk,pool,count} stride
    g_blkArr16.nGrowBy   = 2;
    if (reallocArm) {
        g_blkArr16.pData     = NULL;                     // realloc(NULL,n) = malloc
        g_blkArr16.nCount    = 0;
        g_blkArr16.nCapacity = 0;                        // idx == cap -> realloc arm
        g_blkArr16.bZeroInit = (int32_t)((st.index / 6) % 2);
    } else {
        g_blkArr16.pData     = g_blkBuf16;               // cap 4 > idx 0: no realloc
        g_blkArr16.nCount    = 0;
        g_blkArr16.nCapacity = 4;
        g_blkArr16.bZeroInit = 0;
    }
    memset(g_blkBuf16, 0x33, sizeof(g_blkBuf16));        // same fill both sides/cases

    // SmartHeap's own control + stats block (DAT_0056f934 heap handle,
    // DAT_0056f95c flags, DAT_0056f9b4/b8/bc config, stats counters up to
    // 0x0056fbee) lives in the exe's .data: re-zeroed by the harness before
    // every run, then re-created lazily with a NEW arena address and fresh
    // counters. That state is the 1998 allocator's bookkeeping, not game
    // state, and the pool functions write NOTHING else to .data/.bss, so the
    // whole window is ignored (NONDET 135a: diffs at 0x0056f936/0x0056fbee
    // between two identical runs). Game globals used elsewhere start at
    // 0x00573d1c; nothing in 0x0056f930..0x0056fe30 belongs to them.
    st.ignore(0x0056f930, 0x500);

    void *node = st.call<Fn>(&g_poolGrow16);

    if (useNullArray) {
        st.ret((uint32_t)(node == NULL));                // leaked chunk, NULL back
        st.ret((uint32_t)g_blkArr16.nCount);             // array untouched
        return;
    }
    uint8_t *desc  = (uint8_t *)g_blkArr16.pData;        // slot idx = 0 in both arms
    uint8_t *chunk = (uint8_t *)*(void **)(desc + 0x00); // desc.pChunk (heap addr)
    void    *pHead = g_poolGrow16.pFreeHead;             // after popping one node

    st.ret((uint32_t)(node != NULL));
    st.ret((uint32_t)(node == chunk));                    // pops the first fresh slot
    st.ret(pHead ? (uint32_t)((uint8_t *)pHead - chunk) : 0xffffffffu);
    st.ret((uint32_t)(*(void **)(desc + 0x04) == &g_poolGrow16));
    st.ret((uint32_t)*(int32_t *)(desc + 0x08));          // desc.nCount == nGrow
    st.ret((uint32_t)g_blkArr16.nCount);                  // 1 after push
    st.ret((uint32_t)g_blkArr16.nCapacity);               // 4, or 0+growBy
    st.ret((uint32_t)(g_blkArr16.pData == g_blkBuf16));   // realloc only on arm 5
}

// CNetTransport_ProcessReceivedAck (0x00415520, thiscall ECX=self, stack
// {senderDpid, ackSeqId}, RET 8). Modes: empty queue -> 0; slot match
// (bIsDirectDPID==0, nTarget==slot); direct-DPID match (bIsDirectDPID!=0,
// nTarget==senderDpid, sender NOT in the table); no match (walk to end -> 0).
// Packet refCount pinned >= 2 so the release DEC never reaches 0x00410860's
// free-list walk from THIS site. The unlink (0x00401d80 orig), the 0x00419cb0
// dtor with flag 0 and the +0x254 pool push all land in compared buffers.
// FAST PATH (audit OK) + this gate.
RE_SELFTEST(0x00415520, "CNetTransport_ProcessReceivedAck", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *, uint32_t, uint32_t);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(t, sizeof(CNetTransportSt));

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;                        // static-init CS idiom (49a0 gate)

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 4 * sizeof(NetPlayerSlot));
    st.fill(slots, 4 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 4;                                // scan bound (transport +0x14)
    uint32_t senderDpid;
    int32_t mode = (int32_t)st.range(0, 3);
    int32_t hitSlot = (mode == 1) ? (int32_t)st.range(0, 3) : -1;
    for (int32_t i = 0; i < 4; i++) {
        slots[i].dpid = 0x1000u + (uint32_t)i;       // distinct, never 0x9999
    }
    if (hitSlot >= 0) {
        senderDpid = slots[hitSlot].dpid;
    } else {
        senderDpid = 0x9999u;                        // matches no slot
    }

    SNetRetryQueueNodeSt *nodes = (SNetRetryQueueNodeSt *)st.buf(2, 3 * sizeof(SNetRetryQueueNodeSt));
    st.fill(nodes, 3 * sizeof(SNetRetryQueueNodeSt));

    uint8_t *pkt = (uint8_t *)st.buf(3, 64);         // packet header block view
    st.fill(pkt, 64);
    *(int16_t *)(pkt + 2) = (int16_t)st.range(2, 9); // refCount: DEC never frees

    uint32_t ackSeqId = st.range(1, 100000);
    int32_t chainLen = (mode == 0) ? 0 : (int32_t)st.range(1, 3);
    int32_t matchAt = (chainLen > 0) ? (int32_t)st.range(0, chainLen - 1) : -1;
    for (int32_t j = 0; j < chainLen; j++) {
        nodes[j].pNext = (j + 1 < chainLen) ? &nodes[j + 1] : NULL;
        nodes[j].pPrev = (j > 0) ? &nodes[j - 1] : NULL;
        nodes[j].unk_18 = (j == matchAt) ? ackSeqId : (ackSeqId + 7); // guard: no false match
        nodes[j].pPacketBlock = (j == matchAt) ? (SNetPacketHeaderSt *)pkt : NULL;
        if (j == matchAt) {
            if (mode == 1) {
                nodes[j].bIsDirectDPID = 0;
                nodes[j].nTarget = hitSlot;
            } else {
                nodes[j].bIsDirectDPID = 1;
                nodes[j].nTarget = (int32_t)senderDpid;
            }
        }
    }
    t->reliableRetryQueue.pHead = (chainLen > 0) ? (SNetUnreliableQueueNodeSt *)&nodes[0] : NULL;
    t->reliableRetryQueue.pTail = (chainLen > 0)
        ? (SNetUnreliableQueueNodeSt *)&nodes[chainLen - 1] : NULL;

    st.ret(st.call<Fn>(t, senderDpid, ackSeqId));
}

// Hash nodes live in this NON-compared static (it is dinput.dll .bss, not
// compared, stable in address on both sides): 0x00415260 stamps the node
// expiry with a FRESH timeGetTime() into the node value, which would differ
// between the two runs (same reason 0x00414a40 has no gate). Everything
// addressable from the compared buffers (ppBuckets, the +0x434 pool header)
// only ever points at these statics, so it compares fine.
static CHashNodeMi g_dupNodes[8];

// CNetTransport_CheckDuplicateAndQueueAck (0x00415260, thiscall ECX=self,
// stack {senderDpid, seqId}, RET 8). KNOWN-sender path only (the unknown-
// sender path builds a DirectPlay Send on a vtable - not harnessable).
// Covered: hash-hit duplicate vs fresh-node insert (pool preloaded with
// 0..2 static nodes, nBlockCount=0 so 0x004158f0 never mallocs; insert via
// 0x00491da0 updating the compared bucket), in-batch seq dedupe (early
// return) and the append path. nMaxAckBundles is pinned to 0x10 with count
// <= 3 so the 0x00414df0/0x004114c0 flush branch NEVER runs (its own gates
// cover those callees). FAST PATH (audit OK) + this gate.
// ---- 135a DP/flush fixtures for the 0x00415260 gate ----
// The unknown-sender (DP ladder) and batch-full (flush 0x00414df0 + 0x004114c0)
// arms write timeGetTime-derived values (backoff +0x1d8, coalesce deadlines)
// and heap pointers (grown pool nodes in bucket slots), so their transport,
// bucket array and slots live in file-scope statics: NOT compared, NOT reset
// between runs, and every st.ret() is a derived property (count==pre+1,
// backoff != sentinel, key==seqId, stub call counters). IDirectPlay3 mock:
// object with a static vtable; asm sends via CALL [EDX+0x68] (6 stack args,
// stdcall, 0x004153b9..cb) and GetPlayerCaps via CALL [EDX+0x4c] (4 stack
// args, 0x004153e0..f3); both stubs return per-case constants.
// The pool-GROW node path (0x004158f0 called with nBlockCount>0, heap chunk)
// is driven on the static bucket array - the node itself is heap (invisible).
static CNetTransportSt     g_t5260;             // static transport for arms B/C/D
static NetPlayerSlot       g_slots5260[4];
static CHashNodeMi        *g_buckets5260[4];    // hash->ppBuckets target
static CNetPacketDispatcherSt g_disp5260;       // +0x8c dispatcher (rebuild=0)
static uint32_t g_dpSendHr, g_dpCapsHr;
static int32_t  g_dpSendCalls, g_dpCapsCalls;

static uint32_t __attribute__((stdcall)) StTest_DPSend(void *pDP, uint32_t a, uint32_t b,
                                                       uint32_t c, void *p, uint32_t n)
{
    (void)pDP; (void)a; (void)b; (void)c; (void)p; (void)n;
    g_dpSendCalls++;
    return g_dpSendHr;
}
static uint32_t __attribute__((stdcall)) StTest_DPGetPlayerCaps(void *pDP, uint32_t dpid,
                                                                void *pCaps, uint32_t f)
{
    (void)pDP; (void)dpid; (void)pCaps; (void)f;
    g_dpCapsCalls++;
    return g_dpCapsHr;
}
static uint32_t __attribute__((stdcall)) StTest_DPUnused(void *pDP) { (void)pDP; return 0; }

static void *g_dpVtbl5260[27];                  // slots +0x00..+0x68
static void *g_dpObj5260;                       // the DP object: its +0x00 = vtable

// 0x004158f0 pool fixtures (the 5260 grow arm shares the owned-blocks array;
// the 0x004158f0 gate below drives its own grow cases with these too)
static CFreeListPoolSt g_poolGrow0C;
static CDynArraySt     g_blkArr0C;
static uint8_t         g_blkBuf0C[8 * 0x0c];

RE_SELFTEST(0x00415260, "CNetTransport_CheckDuplicateAndQueueAck", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *, uint32_t, uint32_t);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(t, sizeof(CNetTransportSt));

    // arms by case index: 0 = compared st.buf transport (pre-135a gate, known
    // sender, static hash nodes), 1 = static transport + POOL-GROW node insert,
    // 2 = static transport + unknown sender (DP ladder, mock vtable),
    // 3 = static transport + full ack batch (flush pair 0x00414df0/0x004114c0).
    if (st.index % 4 == 0) {
        NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
        memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
        table->cs.LockCount = -1;

        NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 4 * sizeof(NetPlayerSlot));
        st.fill(slots, 4 * sizeof(NetPlayerSlot));
        table->slots = slots;
        table->count = 4;
        int32_t hitSlot = (int32_t)st.range(0, 3);
        uint32_t senderDpid;
        for (int32_t i = 0; i < 4; i++) {
            slots[i].dpid = 0x1000u + (uint32_t)i;
        }
        senderDpid = slots[hitSlot].dpid;                // always a known sender

        uint8_t *dup = (uint8_t *)t + 0x434;             // CNetSeqIdHashTable
        CFreeListPoolSt *pool = (CFreeListPoolSt *)(dup + 0x00);
        CHashTableMi *hash = (CHashTableMi *)(dup + 0x0c);
        *(uint32_t *)(dup + 0x18) = st.range(1, 100000); // dwPurgeInterval (read-only here)
        hash->nBuckets = 4;
        hash->mask = 0;                                  // bucket = key % 4 (56b0 gate idiom)

        CHashNodeMi **buckets = (CHashNodeMi **)st.buf(2, 4 * sizeof(CHashNodeMi *));
        st.fill(buckets, 4 * sizeof(CHashNodeMi *));
        hash->ppBuckets = buckets;
        for (int32_t i = 0; i < 4; i++) {
            buckets[i] = NULL;
        }

        uint32_t seqId = st.range(1, 100000);            // positive: in-range bucket

        for (int32_t i = 0; i < 8; i++) {
            g_dupNodes[i].key = 0;
            g_dupNodes[i].value = 0;
            g_dupNodes[i].pNext = NULL;
        }
        int32_t poolFree = (int32_t)st.range(0, 2);
        // the pool threads its chain through the node's FIRST dword (+0x00 = key):
        pool->pFreeHead = (poolFree > 0) ? (void *)&g_dupNodes[0] : NULL;
        for (int32_t i = 0; i < poolFree; i++) {
            g_dupNodes[i].key = (uint32_t)(uintptr_t)
                ((i + 1 < poolFree) ? (void *)&g_dupNodes[i + 1] : NULL);
        }
        pool->nBlockCount = 0;                           // never carve on arm 0
        pool->pBlockArray = NULL;

        int32_t bDup = (int32_t)st.range(0, 1);
        int32_t chainLen = bDup ? (int32_t)st.range(1, 2) : (int32_t)st.range(0, 2);
        int32_t matchAt = (bDup && chainLen > 0) ? (int32_t)st.range(0, chainLen - 1) : -1;
        for (int32_t j = 0; j < chainLen; j++) {
            g_dupNodes[4 + j].key = (j == matchAt) ? seqId : (seqId + 3);
            g_dupNodes[4 + j].pNext = (j + 1 < chainLen) ? &g_dupNodes[5 + j] : NULL;
        }
        buckets[seqId % 4u] = (chainLen > 0) ? &g_dupNodes[4] : NULL;

        int32_t offset = hitSlot * 0x43;                 // ackRecords[hitSlot]
        int16_t *pCount = (int16_t *)(t->pad_324 + (0x325 - 0x324) + offset);
        int32_t nCount = (int32_t)st.range(0, 3);
        *pCount = (int16_t)nCount;
        uint32_t *pSeqs = (uint32_t *)(t->pad_324 + (0x327 - 0x324) + offset);
        int32_t batchHit = (nCount > 0) ? (int32_t)st.range(0, 1) : -1;
        for (int32_t i = 0; i < 16; i++) {
            pSeqs[i] = (i == batchHit) ? seqId : (uint32_t)(0x77000000u + i);
        }
        *(int32_t *)((uint8_t *)t + 0x430) = 0x10;       // nMaxAckBundles: never full

        st.ret(st.call<Fn>(t, senderDpid, seqId));
        return;
    }

    // ---------- arms 1..3: the static transport ----------
    memset(&g_t5260, 0, sizeof(g_t5260));
    memset(g_slots5260, 0, sizeof(g_slots5260));
    for (int i = 0; i < 4; i++) {
        g_buckets5260[i] = NULL;
        g_slots5260[i].dpid = 0x1000u + (uint32_t)i;
        g_dupNodes[i].key = 0; g_dupNodes[i].value = 0; g_dupNodes[i].pNext = NULL;
        g_dupNodes[4 + i].key = 0; g_dupNodes[4 + i].value = 0; g_dupNodes[4 + i].pNext = NULL;
    }
    g_slots5260[2].dpid = 0x2000u;                       // local player slot (resolve hit)
    g_dpSendCalls = 0;
    g_dpCapsCalls = 0;

    uint8_t *base = (uint8_t *)&g_t5260;
    NetPlayerTable *stable = (NetPlayerTable *)(base + 0x04);
    stable->cs.LockCount = -1;                           // fake-CS idiom (as arm 0)
    stable->slots = g_slots5260;
    stable->count = 4;
    *(uint32_t *)(base + 0x2c) = 0x2000u;                // dpidLocalPlayer

    uint8_t *dup = base + 0x434;
    CFreeListPoolSt *pool = (CFreeListPoolSt *)(dup + 0x00);
    CHashTableMi *hash = (CHashTableMi *)(dup + 0x0c);
    *(uint32_t *)(dup + 0x18) = 0x1000u;                 // dwPurgeInterval
    hash->nBuckets = 4;
    hash->mask = 0;
    hash->ppBuckets = g_buckets5260;

    // DP mock (asm 0x004153b9..cb: CALL [EDX+0x68], 6 stack args;
    // 0x004153e0..f3: CALL [EDX+0x4c], 4 stack args; stdcall cleanup)
    for (int i = 0; i < 27; i++) {
        g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    }
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(void **)(base + 0x88) = &g_dpObj5260;              // pDirectPlay3

    int32_t arm = (int32_t)(st.index % 4);
    uint32_t seqId = st.range(1, 100000);

    if (arm == 1) {
        // known sender, dup MISS, pool EMPTY -> 0x004158f0 GROWS a chunk
        // (heap nodes; bucket slot + pool fields live in the static transport)
        int32_t hitSlot = (int32_t)st.range(0, 3);
        uint32_t senderDpid = g_slots5260[hitSlot].dpid;
        st.ignore(0x0056f930, 0x500);   // SmartHeap control/stats block (grow arms,
                                        // see the 0x00415780 gate comment)
        pool->pFreeHead = NULL;
        pool->nBlockCount = (int32_t)st.range(1, 3);
        pool->pBlockArray = &g_blkArr0C;                 // grow succeeds here
        g_blkArr0C.pData = g_blkBuf0C;                   // count<cap: no realloc
        g_blkArr0C.nCount = 0;
        g_blkArr0C.nElemSize = 0x0c;
        g_blkArr0C.nCapacity = 4;
        g_blkArr0C.nGrowBy = 2;
        g_blkArr0C.bZeroInit = 0;

        int32_t offset = hitSlot * 0x43;                 // ack record: empty batch, append
        int16_t *pCount = (int16_t *)(base + 0x325 + offset);
        *pCount = 0;
        *(int32_t *)(base + 0x430) = 16;                 // never full
        uint32_t *pSeqs = (uint32_t *)(base + 0x327 + offset);
        for (int i = 0; i < 16; i++) pSeqs[i] = 0x77000000u + (uint32_t)i;

        int32_t r = st.call<Fn>(&g_t5260, senderDpid, seqId);
        CHashNodeMi *head = g_buckets5260[seqId % 4u];   // node lands in the static bucket
        st.ret((uint32_t)r);                             // bNew == 1
        st.ret((uint32_t)(head != NULL && head->key == seqId));
        st.ret((uint32_t)(pool->pFreeHead != NULL));     // chunk threaded, one popped
        st.ret((uint32_t)*pCount);                       // batch count 1
        st.ret(pSeqs[0] == seqId ? 1u : 0u);             // seqId appended
        return;
    }

    if (arm == 2) {
        // UNKNOWN sender (dpid in no slot) -> the whole DP ladder at
        // 0x0041531c..0x0041547e; hash miss with an unservable pool (alloc
        // returns NULL, skip insert).
        uint32_t senderDpid = 0x77777777u;
        stable->count = ((st.index / 4) & 1) ? 4 : 0;    // nMax<=0 scans too
        pool->pFreeHead = NULL;
        pool->nBlockCount = 0;
        pool->pBlockArray = NULL;

        // opcode table pinned (0x00410da0 gate idiom): no lazy 0x00407520
        uint8_t *wireMap = (uint8_t *)st.buf(6, 0x100);
        st.fill(wireMap, 0x100);
        wireMap[3] = 0x61;                               // ack opcode byte, < 0x80
        g_abyWireOpcodeTable_573d3c = wireMap;
        g_bNetOpcodeTableInit_573d38 = 1;

        *(void **)(base + 0x8c) = ((st.index / 4) & 2) ? (void *)&g_disp5260 : NULL;
        g_disp5260.pArray = NULL;
        g_disp5260.pSortedTable = NULL;
        g_disp5260.nSortedCount = 0;
        g_disp5260.bNeedsRebuild = 0;                    // skip 0x00410660
        g_disp5260.bHasPreSendHooks = 0;
        g_disp5260.bHasPostSendHooks = 0;                // skip 0x004119c0/60

        static const uint32_t kHr[4] = { 0u, 5u, 0xffffffd4u, 0x8877010eu };
        uint32_t sel = (uint32_t)((st.index / 4) % 4);
        g_dpSendHr = kHr[sel];
        g_dpCapsHr = (sel & 1u) ? 1u : 0u;               // ladder runs on hr<0
        *(int32_t *)(base + 0x1d0) = (sel & 1u) ? 1 : 0; // backoff threshold
        *(uint32_t *)(base + 0x1d8) = 0x5A5A5A5Au;       // sentinel
        *(uint32_t *)(base + 0x148) = 7;                 // bandwidth pre-values
        *(uint32_t *)(base + 0x150) = 11;
        *(uint32_t *)(base + 0x1c8) = 0;

        int32_t r = st.call<Fn>(&g_t5260, senderDpid, seqId);
        st.ret((uint32_t)r);                             // bNew
        st.ret((uint32_t)g_dpSendCalls);                 // exactly 1 Send
        st.ret((uint32_t)g_dpCapsCalls);                 // hr<0 arm only
        st.ret(*(uint32_t *)(base + 0x1d8) != 0x5A5A5A5Au ? 1u : 0u);
        st.ret(*(uint32_t *)(base + 0x148));             // 8 when hr >= 0
        st.ret(*(uint32_t *)(base + 0x150));             // 16 when hr >= 0
        st.ret(*(uint32_t *)(base + 0x1c8));             // = hr when hr >= 0
        return;
    }

    // arm 3: known sender, dup HIT (bNew=0) and a FULL ack batch ->
    // flush pair 0x00414df0 + 0x004114c0; the Send stub's hr decides
    // whether the flush drained the batch (append) or not (return 0).
    int32_t hitSlot = (int32_t)st.range(0, 3);
    uint32_t senderDpid = g_slots5260[hitSlot].dpid;
    pool->pFreeHead = NULL;
    pool->nBlockCount = 0;
    pool->pBlockArray = NULL;
    g_dupNodes[4].key = seqId;                           // duplicate
    g_dupNodes[4].pNext = NULL;
    g_buckets5260[seqId % 4u] = &g_dupNodes[4];

    int32_t offset = hitSlot * 0x43;
    int16_t *pCount = (int16_t *)(base + 0x325 + offset);
    *pCount = 2;                                         // batch full
    uint32_t *pSeqs = (uint32_t *)(base + 0x327 + offset);
    pSeqs[0] = seqId + 7;
    pSeqs[1] = seqId + 9;
    for (int i = 2; i < 16; i++) pSeqs[i] = 0x77000000u + (uint32_t)i;
    *(int32_t *)(base + 0x430) = 2;                      // nMaxAckBundles == count

    g_dpSendHr = ((st.index / 4) & 1) ? 0u : 0xffffffd4u;
    g_dpCapsHr = 0;
    *(int32_t *)(base + 0x1d0) = 0x7FFFFFFF;             // no backoff write gate
    *(void **)(base + 0x8c) = NULL;                      // no dispatcher hooks
    st.ignore(0x0056f930, 0x500);  // the flush pair may allocate (see 5780 gate)

    int32_t r = st.call<Fn>(&g_t5260, senderDpid, seqId);
    st.ret((uint32_t)r);                                 // 0 when flush failed
    st.ret((uint32_t)*pCount);                           // 1 after append, 2 on fail
    st.ret((uint32_t)(pSeqs[2] == seqId ? 1 : 0));       // appended slot
}

// CFreeListPool_Alloc_0x0C_HashNode (0x004158f0, thiscall ECX=pool, bare RET).
// 135a: pop chain + empty->NULL on compared st.buf fixtures AND the GROW arms
// (static fixtures, derived rets) exactly like the 0x00415780 gate above, at
// the 0x0c node stride. FAST PATH (A122b2 audit OK) + this gate.
// 0x00415a60 Net_PoolGrow20 has NO gate: its whole body allocates (same reason
// 0x00415720 was SKIPPED, s.369); it was read IN FULL in Ghidra this session.
// (g_blkArr0C/g_blkBuf0C are declared above the 0x00415260 gate: the pool-grow
// arm there reuses the same owned-blocks array as the grow arms of this gate.)
RE_SELFTEST(0x004158f0, "CFreeListPool_Alloc_0x0C_HashNode", 300)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CFreeListPoolSt *);

    // arms and derived checks: identical to the 0x00415780 gate, stride 0x0c
    // (same block shape per the rebuilt body comment at net_transport.cpp:5887;
    // the differential test itself verifies that shape against the asm).
    int32_t arm = (int32_t)(st.index % 6);

    if (arm <= 3) {
        CFreeListPoolSt *pool = (CFreeListPoolSt *)st.buf(0, sizeof(CFreeListPoolSt));
        st.fill(pool, sizeof(CFreeListPoolSt));

        uint8_t *nodes = (uint8_t *)st.buf(1, 4 * 0x0c);
        st.fill(nodes, 4 * 0x0c);

        int32_t chainLen = (int32_t)st.range(0, 3);      // 0 = empty pool -> NULL
        for (int32_t i = 0; i < 4; i++) {
            *(void **)(nodes + i * 0x0c) =
                (i + 1 < chainLen) ? (void *)(nodes + (i + 1) * 0x0c) : NULL;
        }
        pool->pFreeHead = (chainLen > 0) ? (void *)nodes : NULL;
        pool->nBlockCount = 0;
        pool->pBlockArray = NULL;

        st.ret(st.call<Fn>(pool));
        return;
    }

    int32_t nGrow = (int32_t)st.range(1, 4);
    bool useNullArray = (arm == 5 && (st.index / 6) % 3 == 2);
    bool reallocArm   = (arm == 5 && !useNullArray);

    g_poolGrow0C.pFreeHead   = NULL;
    g_poolGrow0C.nBlockCount = nGrow;
    g_poolGrow0C.pBlockArray = useNullArray ? NULL : &g_blkArr0C;

    g_blkArr0C.nElemSize = 0x0c;
    g_blkArr0C.nGrowBy   = 2;
    if (reallocArm) {
        g_blkArr0C.pData     = NULL;
        g_blkArr0C.nCount    = 0;
        g_blkArr0C.nCapacity = 0;
        g_blkArr0C.bZeroInit = (int32_t)((st.index / 6) % 2);
    } else {
        g_blkArr0C.pData     = g_blkBuf0C;
        g_blkArr0C.nCount    = 0;
        g_blkArr0C.nCapacity = 4;
        g_blkArr0C.bZeroInit = 0;
    }
    memset(g_blkBuf0C, 0x33, sizeof(g_blkBuf0C));

    st.ignore(0x0056f930, 0x500);  // SmartHeap control block, see 0x00415780 gate

    void *node = st.call<Fn>(&g_poolGrow0C);

    if (useNullArray) {
        st.ret((uint32_t)(node == NULL));
        st.ret((uint32_t)g_blkArr0C.nCount);
        return;
    }
    uint8_t *desc  = (uint8_t *)g_blkArr0C.pData;
    uint8_t *chunk = (uint8_t *)*(void **)(desc + 0x00);
    void    *pHead = g_poolGrow0C.pFreeHead;

    st.ret((uint32_t)(node != NULL));
    st.ret((uint32_t)(node == chunk));
    st.ret(pHead ? (uint32_t)((uint8_t *)pHead - chunk) : 0xffffffffu);
    st.ret((uint32_t)(*(void **)(desc + 0x04) == &g_poolGrow0C));
    st.ret((uint32_t)*(int32_t *)(desc + 0x08));
    st.ret((uint32_t)g_blkArr0C.nCount);
    st.ret((uint32_t)g_blkArr0C.nCapacity);
    st.ret((uint32_t)(g_blkArr0C.pData == g_blkBuf0C));
}

// ============================================================================
// 0x004165c0 CDirectPlayLobby_EnumerateSessionsAndPlayers (I70 chunk 5 gate,
// 135a-extended). SmartHeap self-inits lazily (see the 0x00415780 gate notes)
// so operator new 0x00523420 / CDynArray_Create / CRT_malloc all WORK; the
// records, arrays and strings they build live on the heap, which the harness
// never compares - only the lobby/GUID/password buffers (st.buf), the global
// g_LastDPlayError_5743fc and the derived st.ret values are compared.
// DirectPlay itself is mocked: a static vtable whose slot +0x34 (EnumSessions,
// 6 stack args per 0x00416673..83) and +0x30 (EnumPlayers, 5 args per
// 0x004167c7..e1) are stdcall stubs returning per-case HRESULT constants.
// The EnumSessions stub feeds the ORIGINAL insertion callback at 0x00416e10
// (bool cb(descSrc, p2, flag, CDynArray** slot) RET 0x10, read THIS session:
// new 0x54 + CNetSessionDesc copy-ctor 0x00405b70 + CDynArray insert) with the
// function's own stack desc, exactly like the real DP would; the player-array
// hr decides the free-back vs store arms at 0x004167e8..807.
// Arms by case index (%6): 0 guard pDP==NULL; 1 success + players (hr rand);
// 2 error hr != 0x887700DC with sessions -> dtor cluster; 3 0x887700DC (no
// error store); 4 success, zero sessions; 5 success, bEnumPlayers == 0.
// Unreachable by construction: the four alloc-NULL arms (0x004165f4/61f/
// 6782/6797), the pArr-NULL arms inside cleanup (0x004166a6) and the loop
// (0x0041672e), the negative-i slot arm (0x0041673a) and the i>=count arm
// (0x00416833 tail: nSessions is that count's snapshot). 44 of 52 reachable.
// ============================================================================
static uint32_t g_mockHrSessions, g_mockHrPlayers;
static int32_t  g_mockAddSessions, g_dpCbCalls;
static void    *g_dpVtbl65c0[14];            // +0x30 = idx 12, +0x34 = idx 13
static void    *g_dpObj65c0;

typedef bool (__attribute__((stdcall)) *StEnumCbFn)(void *, void *, int32_t, void *);

static uint32_t __attribute__((stdcall)) StTest_DpEnumSessions(void *pDP, void *pDesc, uint32_t dwFlags,
                                                               StEnumCbFn cb, void *pList, uint32_t resv)
{
    (void)pDP; (void)dwFlags; (void)resv;
    for (int32_t i = 0; i < g_mockAddSessions; i++) {
        cb(pDesc, NULL, 0, pList);           // inserts a copy into *(CDynArray**)pList
        g_dpCbCalls++;
    }
    return g_mockHrSessions;
}
static uint32_t __attribute__((stdcall)) StTest_DpEnumPlayers(void *pDP, void *pGuid, StEnumCbFn cb,
                                                              void *pPlayerArr, uint32_t flags)
{
    (void)pDP; (void)pGuid; (void)cb; (void)pPlayerArr; (void)flags;
    g_dpCbCalls++;
    return g_mockHrPlayers;
}
static uint32_t __attribute__((stdcall)) StTest_DpUnused65c0(void *pDP) { (void)pDP; return 0; }

RE_SELFTEST(0x004165c0, "CDirectPlayLobby_EnumerateSessionsAndPlayers", 300)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CDirectPlayLobbyMi *, const void *,
                                                  int32_t, const char *, uint32_t);

    CDirectPlayLobbyMi *lobby = (CDirectPlayLobbyMi *)st.buf(0, sizeof(CDirectPlayLobbyMi));
    st.fill(lobby, sizeof(CDirectPlayLobbyMi));

    GUID *pGuid = (GUID *)st.buf(1, sizeof(GUID));
    st.fill(pGuid, sizeof(GUID));
    char *password = (char *)st.buf(2, 0x40);
    st.fill(password, 0x40);
    password[0x3f] = 0;                      // SetPassword strcpy stays in-buffer

    int32_t arm = (int32_t)(st.index % 6);
    if (arm == 0) {
        lobby->pDP = NULL;                   // guard path
        st.ret(st.call<Fn>(lobby, pGuid, (int32_t)st.rand(), password, st.rand()));
        return;
    }

    st.ignore(0x0056f930, 0x500);            // SmartHeap control/stats block

    for (int i = 0; i < 14; i++) {
        g_dpVtbl65c0[i] = (void *)&StTest_DpUnused65c0;
    }
    g_dpVtbl65c0[0x30 / 4] = (void *)&StTest_DpEnumPlayers;
    g_dpVtbl65c0[0x34 / 4] = (void *)&StTest_DpEnumSessions;
    g_dpObj65c0 = g_dpVtbl65c0;
    lobby->pDP = (void *)&g_dpObj65c0;

    g_dpCbCalls = 0;
    g_mockHrPlayers = (st.range(0, 2) == 0) ? 0x88770000u : 0u;
    switch (arm) {
    case 1: g_mockHrSessions = 0;          g_mockAddSessions = (int32_t)st.range(1, 2); break;
    case 2: g_mockHrSessions = st.range(1, 0x7fffffff); g_mockAddSessions = (int32_t)st.range(1, 2); break;
    case 3: g_mockHrSessions = 0x887700DCu; g_mockAddSessions = (int32_t)st.range(0, 1); break;
    case 4: g_mockHrSessions = 0;          g_mockAddSessions = 0; break;
    default: g_mockHrSessions = 0;         g_mockAddSessions = (int32_t)st.range(1, 2); break;
    }
    int32_t bEnumPlayers = (arm == 5) ? 0 : 1;

    void *r = st.call<Fn>(lobby, pGuid, bEnumPlayers, password, st.rand());

    // derived comparisons only (the list itself and its records are heap):
    if (r == NULL) {
        st.ret(0u);
        st.ret((uint32_t)-1);
    } else {
        struct ListProbe { void *pArray; int32_t owns; };
        ListProbe *lp = (ListProbe *)r;
        st.ret(1u);
        st.ret((lp->pArray != NULL && lp->owns == 1) ? 1u : 0u);
        int32_t n = (lp->pArray != NULL) ? *(int32_t *)((uint8_t *)lp->pArray + 0x04) : -1;
        st.ret((uint32_t)n);                          // == g_mockAddSessions
        uint32_t playersStored = 0;
        if (lp->pArray != NULL && n > 0 && n == g_mockAddSessions) {
            void *data = *(void **)lp->pArray;
            int32_t stride = *(int32_t *)((uint8_t *)lp->pArray + 0x08);
            for (int32_t i = 0; i < n; i++) {
                void *rec = *(void **)((uint8_t *)data + (size_t)stride * (size_t)i);
                if (rec != NULL && *(void **)((uint8_t *)rec + 0x50) != NULL)
                    playersStored++;
            }
        }
        st.ret(playersStored);                        // == n when hr ok, 0 on error
    }
    st.ret((uint32_t)g_dpCbCalls);                    // sessions + EnumPlayers calls
}

// ---- T20 (session 381): the last net_transport candidate ----

// CNetTransport_PurgeQueuesForPlayerSlot (0x00412070, thiscall ECX = self, stack =
// int32 slot, RET 4 - asm read IN FULL this session from the fnctx slice
// 0x00412070..b2: slot = [ESP+0x14]; slot < 0 -> JL 0x004120ad, both purges skipped;
// else the frame pair {0, slot} is built twice (SUB ESP,8 + PUSH ESI/EDI, struct at
// [ESP+0x8]/[ESP+0xc], 0x00412083 stores slot, 0x00412088/0xa0 zero struct+0 after
// PUSH EAX) and CALL 0x00414480 (unreliable, RET 4) + CALL 0x00414570 (reliable
// retry, RET 4) run - both callees self-tested above in session 366). The
// "live heap nodes" NOT-TESTABLE note at line 919 (session 359) no longer applies:
// with pPacketBlock NULL Transport_ReleasePacketRef does nothing and Queue_Unlink /
// Pool_PushNode only touch the st.buf fixtures and the +0x230/+0x254 free lists.
// The key pair the callees compare is (key[0], key[1]) = (0, slot). Quirk from the
// 0x00414480 body (net_transport.cpp:4628): the unlink candidate STARTS as the key
// struct itself, so a queued node that does NOT match unlinks and recycles the
// frame - its +0x14 would be frame garbage -> fault. Therefore every node placed
// on an unreliable queue carries the matching pair (0, slot); queue 1's node covers
// the second iteration, and the negative-slot case skips both purges. The reliable
// walk (net_transport.cpp:4657) starts its candidate NULL, so a NON-matching pair
// is safe there too (50% of the cases).
RE_SELFTEST(0x00412070, "CNetTransport_PurgeQueuesForPlayerSlot", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetTransportSt *, int32_t);

    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(pThis, sizeof(CNetTransportSt));
    pThis->freeListUnreliableNodes.pFreeHead = NULL;
    pThis->freeListReliableNodes.pFreeHead = NULL;
    pThis->unreliableQueues[2].pHead = NULL;
    pThis->unreliableQueues[2].pTail = NULL;

    int32_t slot = (int32_t)((st.range(0, 3) == 0)
                             ? (uint32_t)-(int32_t)st.range(1, 8)   // 25%: skip both purges
                             : st.range(0, 3));

    SNetUnreliableQueueNodeSt *u0 =
        (SNetUnreliableQueueNodeSt *)st.buf(1, sizeof(SNetUnreliableQueueNodeSt));
    SNetUnreliableQueueNodeSt *u1 =
        (SNetUnreliableQueueNodeSt *)st.buf(2, sizeof(SNetUnreliableQueueNodeSt));
    SNetRetryQueueNodeSt *r =
        (SNetRetryQueueNodeSt *)st.buf(3, sizeof(SNetRetryQueueNodeSt));
    st.fill(u0, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(u1, sizeof(SNetUnreliableQueueNodeSt));
    st.fill(r, sizeof(SNetRetryQueueNodeSt));
    u0->pNext = u0->pPrev = NULL; u0->pPacketBlock = NULL;
    u1->pNext = u1->pPrev = NULL; u1->pPacketBlock = NULL;
    r->pNext = r->pPrev = NULL;   r->pPacketBlock = NULL;
    u0->bIsDirectDPID = 0; u0->dwTarget = (uint32_t)slot;   // must match {0, slot}
    u1->bIsDirectDPID = 0; u1->dwTarget = (uint32_t)slot;

    pThis->unreliableQueues[0].pHead = pThis->unreliableQueues[0].pTail =
        (st.range(0, 2) == 0) ? NULL : u0;
    pThis->unreliableQueues[1].pHead = pThis->unreliableQueues[1].pTail =
        (st.range(0, 1) == 0) ? NULL : u1;

    if (st.range(0, 1) == 0) {                            // 50%: reliable node present
        pThis->reliableRetryQueue.pHead = (SNetUnreliableQueueNodeSt *)r;
        pThis->reliableRetryQueue.pTail = (SNetUnreliableQueueNodeSt *)r;
        if (st.range(0, 1)) {
            r->bIsDirectDPID = 0; r->nTarget = slot;      // match -> unlink + recycle
        } else {
            r->bIsDirectDPID = (int32_t)st.rand();        // mismatch -> untouched
            r->nTarget = (int32_t)st.rand();
        }
    } else {
        pThis->reliableRetryQueue.pHead = NULL;
        pThis->reliableRetryQueue.pTail = NULL;
    }

    st.call<Fn>(pThis, slot);
}
// M127d-4: 0x00417040 DPSessionCompare / 0x004170b0 DPPlayerCompare are rebuilt in
// net_transport.cpp but cannot be RE_REPLACE'd (check_hooks.py rule (a) at a LAB_ VA;
// see the st_d3dapp.cpp note). When the extra_entries.tsv rows land, re-add hooks +
// tests: st.buf slot arrays of record pointers; DPSession fills two 0x18-byte records
// and forces the 16 key bytes equal; DPPlayer forces an equal byte prefix + one equal
// zero byte at slot+0x08+2n (p[0] landing spots) so the unsigned loop stays in-buffer.

// ============================================================================
// 136c chunk 1 (session 363): 0x0040efa0, 0x0040f260, 0x0040fc00, 0x0040fc80
// now carry RE_SELFTESTs; 0x0040f450, 0x0040f9d0, 0x0040f9f0 and 0x0040fcc0 are
// skipped with reasons. All asm quotes are from the pack dumps (asm.py) read
// THIS session.
// ============================================================================

// RE_SELFTEST_SKIP(0x0040f450): CNetTransport_Ctor - heap everywhere: 4 x
// CDynArray_Create 0x0040f900 (malloc 0x005230f0), the 512 KiB arena
// 0x005230f0(0x80000) stored at self+0x30c, CFreeListPool_Alloc 0x004120c0
// (first free-list node), Mem_Alloc 0x00523420 for the dispatcher,
// InitializeCriticalSection [0x00600588]; every fresh heap address lands in the
// compared self buffer (NONDET) and each case-side re-creates the SmartHeap
// arena (Q52 32-bit VA cliff - the suite sits right on that margin). The 10-entry
// handler table + CDynArray_InsertAt 0x00409c40 needs the dispatcher heap object.
// asm read THIS session (pack dump 0x0040f450..f8f3, RET 0xc).
// RE_SELFTEST_SKIP(0x0040f9d0): CNetTransport_ScalarDeletingDtor - the flags&1
// arm calls Mem_Free(self) (0x00523220, ADD ESP,4): freeing an st.buf fixture
// pointer corrupts SmartHeap for the rest of the suite; the flags&1==0 arm still
// runs the full Dtor below. asm THIS session (pack dump 0x0040f9d0..eb, RET 4).
// RE_SELFTEST_SKIP(0x0040f9f0): CNetTransport_Dtor - Mem_Free chain (0x00523220)
// over self+0x444 hash buckets, every pBlockArray[] entry of the three pools,
// the 512 KiB raw buffer (self+0x30c), the 5 coalesce buffers (0x0040faf3 loop
// [ESI-0x20] from self+0x30c) and the two inline CDynArray destroys: all heap
// or fixture pointers, so no differential fixture exists; plus DP
// Release/DestroyGroup through the +0x88 vtable and CDynArray_Destroy 0x0040fbd0.
// Needs the heap Ctor fixture that the 0x0040f450 skip already excludes. asm THIS
// session (pack dump 0x0040f9f0..fbc3, RET).
// RE_SELFTEST_SKIP(0x0040fcc0): CNetTransport_OpenDirectPlaySession - Open
// ([ECX+0x60], 0040fcee) and GetCaps ([ECX+0x38], 0040fd20/0040fd84) could be
// mocked, but the tail CALL 0x0040fea0 (0040fe94) runs CNetTransport_
// CreateLocalPlayerAndStartWorker: CreateEventA + _beginthread - a live worker
// thread and OS handles written into globals across the per-side .data reset
// (same verdict as the P119e fea0 note). The self-test patches only the target
// VA, so the tail cannot be mocked either. asm THIS session (pack dump
// 0x0040fcc0..fe9c, RET 0x10).

// CNetSyncBarrier_AreAllActivePlayersReady (0x0040efa0, thiscall ECX = barrier
// handler, stack arg1 = session, RET 4; pack asm 0x0040efa0..f00d THIS session):
// fixed loop EBX = 0..3 (0040efee..f2 JL; the CMP EBX,-1 arm at 0040efaf is dead);
// per iteration EnterCriticalSection(session+0x34) [0x0060058c], dpid =
// [[session+0x0c] + EBX*0x20] (0040efc5..ce, table stride 0x20, dpid at entry
// +0x00), LeaveCriticalSection [0x00600618], active = (dpid != 0) (XOR/SETNZ
// 0040efdb..df); active && handler+0x10+EBX*4 == 0 -> return 0 (0040f006); after
// the loop return (handler+0x20 == 0) (SETZ 0040effb). CS fixture = the 0x0040ee30
// recipe (st_net_sync.cpp:4388): InitializeCriticalSection on the session buffer
// (must reach +0x4c); balanced Enter/Leave leaves the CS bytes identical on both
// sides (LockCount back to -1, no event without contention), so no st.ignore.
// The P119a "copies nondeterministic OS heap pointers" claim was wrong (the CS
// event is never created single-threaded).
typedef int (__attribute__((thiscall)) *AreReady_t)(void *, void *);
RE_SELFTEST(0x0040efa0, "CNetSyncBarrier_AreAllActivePlayersReady", 300)
{
    uint8_t *h = (uint8_t *)st.buf(0, 0x28);     // playerReady[4] +0x10, bLastNotReady +0x20
    st.fill(h, 0x28);
    uint8_t *s = (uint8_t *)st.buf(1, 0x50);     // session: pPlayers +0x0c, CS +0x34..+0x4c
    memset(s, 0, 0x50);
    InitializeCriticalSection((LPCRITICAL_SECTION)(s + 0x34));
    uint8_t *pl = (uint8_t *)st.buf(2, 4 * 0x20);
    st.fill(pl, 4 * 0x20);                       // st.fill: stale-content NONDEF lesson (s362)
    *(uint32_t *)(s + 0x0c) = (uint32_t)(uintptr_t)pl;
    for (int i = 0; i < 4; i++)                  // 4 active/inactive players x ready/notready
        *(uint32_t *)(pl + i * 0x20) = (st.range(0, 1)) ? (st.rand() | 1u) : 0u;
    for (int i = 0; i < 4; i++)
        *(uint32_t *)(h + 0x10 + i * 4) = (st.range(0, 1)) ? (st.rand() | 1u) : 0u;
    *(uint32_t *)(h + 0x20) = (st.range(0, 1)) ? (st.rand() | 1u) : 0u;
    st.ret(st.call<AreReady_t>(h, s));
    for (int i = 0x10; i <= 0x20; i += 4)
        st.ret(*(uint32_t *)(h + i));            // buffer unchanged (function only reads it)
}

// st_ntPinTime/st_ntRestoreTime are defined in the 136c chunk-2 block below
// (st_net_transport.cpp:3390 area); the 0x0040f260 arm 3 needs them for the
// ServiceSendQueuesAndTimeouts tail, so declare them before this test.
static void st_ntPinTime(void);
static void st_ntRestoreTime(void);

// NetSend_BroadcastOpcode_0A (0x0040f260, thiscall ECX = transport, stack arg1 =
// pData, RET 4; pack asm 0x0040f260..9e THIS session): lazy gate [0x00573d38]
// -> 0x00407520 (0040f26d); peerMask [0x005745b8] -> local slot E-0x4 (0040f27d)
// passed by address (0040f28f LEA EAX,[ESP+0x14]); wire byte = [0x00573d3c]
// +0x0a (MOV DL 0040f285) pushed as the stale-high EDX dword (0040f293); CALL
// 0x00414650 (transport, &mask, wire, pData, 0x10, reliable 1, extra 0).
// M145-34: g_5745b8 used to be pinned 0 on every case, so the callee's mask-0
// head (00414660 CMP ECX,EBP / JZ 0x004148a5) returned 1 and NONE of the
// wrapper's arguments was ever read. Arms 2/3 pass a non-zero mask and run the
// callee for real. The callee CNetTransport_SendPacketByPeerMask 0x00414650 IS
// rebuilt (net_transport.cpp:4632) and has its own gate (RE_SELFTEST 120 cases
// at st_net_transport.cpp:6431), but the self-test installs no hooks in the
// child, so in this test it runs as the original bytes on BOTH sides and only
// the wrapper differs - which is exactly what this gate is for. Callee facts
// read in asm THIS session (0x00414650 dump):
//   00414663 JZ 0x004148a5                     mask == 0 -> RET 1 (old pin)
//   00414669 CMP arg5(reliable) / JZ 0x004146fb - our wrapper passes 1, so EBP=1
//   0041467b CMP [transport+0x220],0 / JZ 0x0041468f -> +0x220 != 0 selects the
//          header-5 branch at 0x00414683 (EBP=1, EDI=5, NO seq-id call);
//          +0x220 == 0 would run CNetTransport_AllocateNextReliableSeqId
//          0x004149a0 and header 9, so arm 2/3 pin +0x220 = 1.
//   004146b1 CALL 0x004148e0 (ECX = transport+0x30c, size = EDI + 0x10 = 0x15)
//   004146b6 TEST EAX / JZ 0x0041473e -> 00414742 CMP EBP,0 -> RET 0 (arm 2)
//   success: 004146be LEA ECX,[EDI+ESI-4] / 004146ca MOV word [EAX],CX  (0x11)
//            004146c2 MOV word [EAX+2],0 (refCount), 004146d9 MOV byte [EAX+4],
//            DL = the wire opcode (NO 0x80: that leg is the EBP==0 branch),
//            00414730 MOVSD/MOVSB copies 0x10 bytes from pData to block+5.
//   00414756 arg6 == 0 -> no out-seq store; 00414760 CMP [transport+0x224],0 /
//   JZ 0x00414809 (the per-peer loop, 00414814 uses [transport+0x14] slots = 0 ->
//   JLE 0x0041488a); 0041488a refCount == 0 -> 00414899 CALL 0x00410860 (free)
//   and 0041489e CALL 0x00414bf0 (service: zeroed transport + pinned now, the
//   0x00414bf0 gate recipe) -> RET 1.
// The packet heap fixture is the 0x004148e0 gate's recipe
// (st_net_transport.cpp:1954-2005 as read THIS session): one pool descriptor so
// 0x00415780 never carves a block, pBlockArray NULL, and for arm 3 one free
// block of the exact internal need (0x15 + 4) over an st.buf arena - so the
// size word, the opcode byte and the copied payload all land in compared bytes.
typedef int (__attribute__((thiscall)) *Bcast0A_t)(void *, void *);
RE_SELFTEST(0x0040f260, "NetSend_BroadcastOpcode_0A", 240)
{
    CNetTransportSt *pThis = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(pThis, 0, sizeof(CNetTransportSt));   // queue/peer fields 0 (see above)
    uint8_t *tr = (uint8_t *)pThis;
    uint8_t *pd = (uint8_t *)st.buf(1, 0x40);
    st.fill(pd, 0x40);
    uint8_t *tbl = (uint8_t *)st.buf(2, 0x50);
    uint8_t *raw = (uint8_t *)st.buf(3, 0x40);
    SNetPacketHeapNodeSt *f1 = (SNetPacketHeapNodeSt *)st.buf(4, sizeof(SNetPacketHeapNodeSt));
    SNetPacketHeapNodeSt *desc = (SNetPacketHeapNodeSt *)st.buf(5, sizeof(SNetPacketHeapNodeSt));

    int32_t arm = (int32_t)(st.index % 6);       // 0 lazy init (mask 0), 1 mask 0,
                                                // 2..4 mask != 0 + alloc fail,
                                                // 5 mask != 0 + full write path
    bool lazy = (arm == 0);
    if (lazy) {
        st.ignore(0x0056f920, 0x400);            // SmartHeap stats: 0x00407520 allocates
        g_bNetOpcodeTableInit_573d38 = 0;
    } else {
        st.fill(tbl, 0x50);
        tbl[0x0a] = (uint8_t)st.range(1, 0x60);  // the wire byte the wrapper reads
        g_abyWireOpcodeTable_573d3c = tbl;
        g_bNetOpcodeTableInit_573d38 = 1;
    }
    g_5745b8 = (arm >= 2) ? (st.rand() | 1u) : 0u;   // mask-0 pin only on arms 0/1

    if (arm >= 2) {
        tr[0x220] = 1;                            // header-5 branch (no 0x004149a0)
        CNetPacketHeapSt *heap = (CNetPacketHeapSt *)(tr + 0x30c);
        heap->freeListNodes.pBlockArray = NULL;   // the 0x004148e0 gate recipe:
        heap->freeListNodes.nBlockCount = 0;      // the pool always holds one
        heap->freeListNodes.pFreeHead = desc;     // descriptor, so no new block
        *(void **)(uintptr_t)desc = NULL;
        st.fill(f1, sizeof(SNetPacketHeapNodeSt));
        st.fill(raw, 0x40);
        heap->pUsedBlocksHead = NULL;
        if (arm == 5) {
            f1->pData = raw;
            f1->nSize = 0x15 + 4;                // exact internal need -> consume
            f1->pPrev = NULL;
            f1->pNext = NULL;
        } else {
            heap->pFreeBlocksHead = NULL;        // 0x004148e0 case 0 -> NULL block
        }
        if (arm == 5) {
            heap->pFreeBlocksHead = f1;
            // The tail CALL 0x00414bf0 always runs (0x0041489e). Keep it cheap
            // and leak-free - the 0x00414bf0 gate's arms 1/2 recipe (read THIS
            // session, st_net_transport.cpp:5844-5866): +0x450 = now + 1 skips
            // the hash walk (that is where its iterator malloc lives, and the
            // Q52 SmartHeap margin says a gate must not lean on it), +0x19c = 1
            // (> +0x1d4) skips the flush tail; the queue sweeps then see only
            // the empty queues of this fixture. 0x11223344 is the pinned clock
            // (ST_NT_FIXED_NOW, defined further down this file).
            *(uint32_t *)(tr + 0x450) = 0x11223345u;
            *(uint32_t *)(tr + 0x19c) = 1;
            st_ntPinTime();                      // 0x00414bf0 reads the clock
        }
    }

    int r = st.call<Bcast0A_t>(pThis, pd);
    if (arm == 5) st_ntRestoreTime();
    if (lazy && g_abyWireOpcodeTable_573d3c != 0)
        g_abyWireOpcodeTable_573d3c = (uint8_t *)(uintptr_t)1;   // fresh heap addr -> sentinel
    st.ret(r);
    st.ret(g_bNetOpcodeTableInit_573d38);        // lazy arm: init flag set by the callee
}

// Mock IDirectPlay3A_Re vtables for the dummy-group lock/unlock (same shape as
// the 0x004165c0 test above: file statics, all slots pre-set to a never-called
// stub; DLL-side statics are NOT reset per side, so the bodies re-zero the
// capture variables before st.call).
static uint32_t   g_mockHrFC00;                  // hr the CreateGroup stub returns
static uint32_t   g_fc00Seen;                    // arg-check bitmask from the stub
static uint32_t   g_fc00Wrote;                   // 1 if the stub wrote the DPID
static uint32_t   g_fc80SeenId, g_fc80Calls;
static void      *g_dpVtblFC[10];                // shared vtbl pool (slots 0..9)
static void      *g_dpObjFC;                     // fake COM object (slot 0 = vtbl)
static uint32_t __attribute__((stdcall)) StTest_DpUnusedFC(void *pDP) { (void)pDP; return 0; }

// CNetTransport_LockSessionViaDummyGroup (0x0040fc00, thiscall ECX = self, bare
// RET; pack asm 0x0040fc00..74 THIS session): [self+0x138] == 0 -> 1 (0040fc0e);
// [self+0x1cc] != 0 -> 1 (0040fc28); else the SNetDPName {dwSize 0x10, dwFlags 0,
// short = long = 0x005416a0 "locked"} is built in the SUB ESP,0x10 frame
// (0040fc32..57) and CALL [lpVtbl+0x14] CreateGroup(this, &self+0x1cc, pName, 0,
// 0, 0) runs as 6-arg stdcall (3 PUSH 0 + 3 real args, caller ADD ESP,0x10 for
// the frame); return (hr == 0) (XOR/SETZ 0040fc67..6c). The stub checks every
// pushed argument (lpidGroup = pThis+0x1cc = the LEA EDX,[ECX+0x1cc] at
// 0040fc1e) and writes 0xBEEF0001 only on hr == 0.
static HRESULT __attribute__((stdcall)) StTest_DpCreateGroupFC(
        void *pDP, uint32_t *lpidGroup, SNetDPName *pName, void *pData,
        uint32_t cbData, uint32_t dwFlags)
{
    uint32_t seen = 0;
    if (lpidGroup == (uint32_t *)((uint8_t *)pDP + 0x1cc)) seen |= 1;
    if (pName->dwSize == 0x10 && pName->dwFlags == 0) seen |= 2;
    if (pName->lpszShortNameA == (char *)0x005416a0 &&
        pName->lpszLongNameA == (char *)0x005416a0) seen |= 4;
    if (pData == NULL && cbData == 0 && dwFlags == 0) seen |= 8;
    g_fc00Seen = seen;
    if (g_mockHrFC00 == 0) { *lpidGroup = 0xBEEF0001u; g_fc00Wrote = 1; }
    return (HRESULT)g_mockHrFC00;
}

typedef int (__attribute__((thiscall)) *LockFC_t)(void *);
RE_SELFTEST(0x0040fc00, "CNetTransport_LockSessionViaDummyGroup", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x210);
    memset(self, 0, 0x210);
    int arm = (int)(st.index % 4);               // 0 not host, 1 dpid already set,
    *(uint32_t *)(self + 0x138) = (arm == 0) ? 0u : (st.rand() | 1u);
    *(uint32_t *)(self + 0x1cc) = (arm == 1) ? (st.rand() | 1u) : 0u;
    if (arm >= 2) {                              // 2 CreateGroup hr 0, 3 CreateGroup hr fail
        for (int i = 0; i < 10; i++) g_dpVtblFC[i] = (void *)&StTest_DpUnusedFC;
        g_dpVtblFC[0x14 / 4] = (void *)&StTest_DpCreateGroupFC;
        g_dpObjFC = g_dpVtblFC;
        *(uint32_t *)(self + 0x088) = (uint32_t)(uintptr_t)&g_dpObjFC;
    }
    g_mockHrFC00 = (arm == 3) ? 0x887700DCu : 0u;
    g_fc00Seen = 0;
    g_fc00Wrote = 0xDEAD;                        // sentinel: stub never ran
    st.ret(st.call<LockFC_t>(self));
    st.ret(g_fc00Seen);
    st.ret(g_fc00Wrote);
    st.ret(*(uint32_t *)(self + 0x1cc));         // stub-written DPID / untouched
}

// CNetTransport_UnlockSessionViaDummyGroup (0x0040fc80, thiscall ECX = self, bare
// RET; pack asm 0x0040fc80..b4 THIS session): [self+0x138] == 0 or [self+0x1cc]
// == 0 -> 1 (0040fc8b/95); else CALL [lpVtbl+0x20] DestroyGroup(this, dpid)
// (2-arg stdcall: PUSH ECX,EAX; 0040fca1), the hr is ignored, 0 is stored to
// [self+0x1cc] (0040fca4) and 1 is always returned (0040fcae).
static HRESULT __attribute__((stdcall)) StTest_DpDestroyGroupFC(void *pDP, uint32_t idGroup)
{
    (void)pDP;
    g_fc80SeenId = idGroup;
    g_fc80Calls++;
    return 0;
}

typedef int (__attribute__((thiscall)) *UnlockFC_t)(void *);
RE_SELFTEST(0x0040fc80, "CNetTransport_UnlockSessionViaDummyGroup", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x210);
    memset(self, 0, 0x210);
    int arm = (int)(st.index % 3);               // 0 not host (+0x1cc SET -> guard leg),
    *(uint32_t *)(self + 0x138) = (arm == 0) ? 0u : (st.rand() | 1u);
    uint32_t dpid = st.rand() | 1u;
    // M145-34: arm 0 used to pin +0x1cc = 0 as well, so "bIsHost == 0 but a dummy
    // group IS locked" (0040fc8b JZ with [ESI+0x1cc] != 0) was never run and the
    // guard could have been deleted from the rebuild without any case failing.
    // Now arm 0 = 0x138 zero + 0x1cc non-zero (no call, +0x1cc must stay dpid:
    // the MOV [ESI+0x1cc],0 at 0040fca4 is inside the guarded block),
    // arm 1 = host + dpid 0 (0040fc95 JZ), arm 2 = both set (CALL [EDX+0x20]).
    *(uint32_t *)(self + 0x1cc) = (arm == 1) ? 0u : dpid;
    for (int i = 0; i < 10; i++) g_dpVtblFC[i] = (void *)&StTest_DpUnusedFC;
    g_dpVtblFC[0x20 / 4] = (void *)&StTest_DpDestroyGroupFC;
    g_dpObjFC = g_dpVtblFC;
    *(uint32_t *)(self + 0x088) = (uint32_t)(uintptr_t)&g_dpObjFC;
    g_fc80SeenId = 0;
    g_fc80Calls = 0;
    st.ret(st.call<UnlockFC_t>(self));           // always 1
    st.ret(g_fc80Calls);                          // 1 only when host && dpid
    st.ret(g_fc80SeenId);                         // == the dpid pushed at 0040fc9d
    st.ret(*(uint32_t *)(self + 0x1cc));          // 0 after the call, else untouched
}

// =========================================================================
// 136c chunk 2 (session 364): 0x0040fea0, 0x0040ffa0, 0x0040ffe0, 0x00410290,
// 0x004103e0, 0x004104d0, 0x00410660, 0x00410940. All asm quoted in the pack
// was read IN FULL this session (asm sections of the pack).
//
// RE_SELFTEST_SKIP(0x0040fea0): pack asm 0x0040fea0..ff98 THIS session - the
// tail 0x0040ff5e..82 PUSH self/PUSH 0x00413c20/0 + CALL 0x005287c0 (_beginthread)
// starts the REAL worker thread 0x00413c20 on the fixture transport (it races the
// case comparison and needs the CRT per-thread-data block the self-test never
// initialises - Q51). CreateEventA (CALL [0x0060057c] at 0x0040fee4) and DP
// CreatePlayer (CALL [EDX+0x18] at 0x0040ff1f) mock fine - the 0x0040ffa0 gate
// below proves the vtable part - but the thread start cannot be neutralised.
// =========================================================================

// Pin timeGetTime for 0x0040ffe0 / 0x00410940 (original side: CALL [0x006007b0];
// rebuilt side: imp_timeGetTime = timeGetTime via cursor.h:201, i.e. THIS DLL's
// winmm import). Recipe = st_net_sync.cpp:2996-3019 (read THIS session; the
// st_net_opcodes.cpp:16-56 header explains the .idata protection and restoring).
extern "C" void *st_nt_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_ntFixedTimeGetTime(void) { return 0x11223344u; }
#define ST_NT_FIXED_NOW 0x11223344u
static uint32_t st_ntSavedTimeIat;
static void *st_ntSavedOurIat;
static DWORD st_ntOurIatOldProt;

static void st_ntPinTime(void)
{
    st_ntSavedTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_ntFixedTimeGetTime;
    VirtualProtect(&st_nt_imp_timeGetTime, sizeof st_nt_imp_timeGetTime, PAGE_READWRITE,
                   &st_ntOurIatOldProt);
    st_ntSavedOurIat = st_nt_imp_timeGetTime;
    st_nt_imp_timeGetTime = (void *)&re_st_ntFixedTimeGetTime;
}

static void st_ntRestoreTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_ntSavedTimeIat;
    st_nt_imp_timeGetTime = st_ntSavedOurIat;
    VirtualProtect(&st_nt_imp_timeGetTime, sizeof st_nt_imp_timeGetTime,
                   st_ntOurIatOldProt, &tmp);
}

// CNetTransport_CloseDirectPlaySession (0x0040ffa0, thiscall ECX=self, bare RET;
// pack asm 0x0040ffa0..ffd4 THIS session): pDP NULL -> 1 (0040ffad); dpid at
// [self+0x2c] nonzero -> CALL [EDX+0x24] DestroyPlayer (hr ignored, no Jcc at
// 0040ffc2); then [ESI+0x88] is RELOADED (0040ffc2) and CALL [EAX+0x10] Close;
// return = (Close hr == 0) via NEG/SBB/INC (0040ffce..d3). Whole body mocks on
// the chunk-1 g_dpVtblFC pool (Close slot idx 4, DestroyPlayer idx 9) - the
// file header's "0x0040ffa0 needs a live DP session" was wrong.
static uint32_t   g_c2CloseHr, g_c2CloseCalls, g_c2DestroyCalls, g_c2SeenDestroyId;

static uint32_t __attribute__((stdcall)) StTest_DpCloseC2(void *pDP)
{
    (void)pDP;
    g_c2CloseCalls++;
    return g_c2CloseHr;
}
static uint32_t __attribute__((stdcall)) StTest_DpDestroyPlayerC2(void *pDP, uint32_t idPlayer)
{
    (void)pDP;
    g_c2DestroyCalls++;
    g_c2SeenDestroyId = idPlayer;
    return 0;
}

typedef int (__attribute__((thiscall)) *CloseSessionC2_t)(uint8_t *);
RE_SELFTEST(0x0040ffa0, "CNetTransport_CloseDirectPlaySession", 200)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x90);   // covers +0x2c dpid, +0x88 pDP
    memset(self, 0, 0x90);

    int arm = (int)(st.index % 4);
    uint32_t dpid = st.rand() | 1u;
    // hr from the body's rng draw: same sequence on both sides
    g_c2CloseHr = (arm == 3) ? st.rand() | 0x80000000u : (st.index % 2 ? 0u : st.rand());
    g_c2CloseCalls = 0;
    g_c2DestroyCalls = 0;
    g_c2SeenDestroyId = 0;

    if (arm != 0) {
        for (int i = 0; i < 10; i++) g_dpVtblFC[i] = (void *)&StTest_DpUnusedFC;
        g_dpVtblFC[0x10 / 4] = (void *)&StTest_DpCloseC2;
        g_dpVtblFC[0x24 / 4] = (void *)&StTest_DpDestroyPlayerC2;
        g_dpObjFC = g_dpVtblFC;
        *(uint32_t *)(self + 0x088) = (uint32_t)(uintptr_t)&g_dpObjFC;
        *(uint32_t *)(self + 0x02c) = (arm == 1) ? 0u : dpid;
    }

    st.ret(st.call<CloseSessionC2_t>(self));      // (Close hr == 0) ? 1 : 0, 1 if pDP NULL
    st.ret(g_c2CloseCalls);                        // 1 iff pDP != NULL
    st.ret(g_c2DestroyCalls);                      // 1 iff pDP != NULL && dpid != 0
    st.ret(g_c2SeenDestroyId);                     // == the dpid pushed at 0040ffbd
}

// CNetTransport_PurgeExpiredReceivedSeqIds (0x00410290, thiscall ECX = the
// 0x20-byte seqid hash header (transport +0x434 view), stack {now}, RET 4;
// pack asm 0x00410290..03d0 THIS session). now is an ARGUMENT - no clock.
// Covered: the 0x00410298 JC early out; the full sweep (heap iterator 8 B
// {bucketIdx, node} via 0x004102a6 malloc / 0x004103b7 free - heap is not
// compared; case count kept at 150 for the Q52 VA margin), the dead
// prologue-node branch (0x004102cd, pCurrentNode was just cleared), the
// bucket-walk with SIGNED bound compare (CMP/JGE 0x004102e7 - the -1 start),
// the value-vs-now test (0x00410312 CMP/JC), the re-find-by-key chain scan
// (0x0041037a) including its QUIRKS: a stale pToRemove survives when the
// re-find misses (0x00410378/89 JZ 0x004103ae leaves [ESP+0x10] set) and a
// duplicate key removes the FIRST chain match, not the node iterated. The
// node recycle (0x004103a0..ac: key dword becomes the pool next) links only
// st.buf addresses (stable both sides). Mask 0 = DIV by nBuckets (always 4
// here, no fault path), mask 3 = AND.
// Hash header mirror at raw offsets (CNetSeqIdHashTable): +0x00 pool.pFreeHead,
// +0x04 pool.nBlockCount, +0x08 pool.pBlockArray, +0x0c hash.nBuckets,
// +0x10 hash.ppBuckets, +0x14 hash.mask, +0x18 dwPurgeInterval, +0x1c next.
RE_SELFTEST(0x00410290, "CNetTransport_PurgeExpiredReceivedSeqIds", 150)
{
    typedef void (__attribute__((thiscall)) *PurgeSeqIds_t)(uint8_t *, uint32_t);

    // the 0x005230f0/0x00523220 iterator alloc/free stamps SmartHeap's control
    // block in .data (Q52; 0x0056f936 counters move per run) - ignore the block,
    // the session-363 recipe for heap-touching gates.
    st.ignore(0x0056f920, 0x400);

    uint8_t *tbl = (uint8_t *)st.buf(0, 0x20);
    st.fill(tbl, 0x20);
    CHashTableMi *hash = (CHashTableMi *)(tbl + 0x0c);
    CHashNodeMi **buckets = (CHashNodeMi **)st.buf(1, 4 * sizeof(CHashNodeMi *));
    CHashNodeMi *nodes = (CHashNodeMi *)st.buf(2, 3 * sizeof(CHashNodeMi));
    st.fill(buckets, 4 * sizeof(CHashNodeMi *));
    st.fill(nodes, 3 * sizeof(CHashNodeMi));

    uint32_t now = st.range(1, 0x1000);
    hash->nBuckets = 4;                                   // DIV-safe
    hash->mask = (st.range(0, 1) != 0) ? 3u : 0u;
    hash->ppBuckets = buckets;
    *(uint32_t *)(tbl + 0x18) = st.range(1, 0xffff);      // dwPurgeInterval
    for (int i = 0; i < 4; i++) buckets[i] = NULL;

    // free pool: nodes[0] ONLY (nodes[1..] are the chain inputs, kept disjoint);
    // chain nodes recycled during the sweep join the pool - that output is compared.
    int poolFree = (int)st.range(0, 1);
    *(uint32_t *)(tbl + 0x00) = (poolFree > 0) ? (uint32_t)(uintptr_t)&nodes[0] : 0u;
    if (poolFree > 0) nodes[0].key = 0u;                  // pool-terminating link
    *(uint32_t *)(tbl + 0x04) = 0;                        // nBlockCount (unused here)
    *(uint32_t *)(tbl + 0x08) = 0;                        // pBlockArray

    // chain in bucket 1: 0..2 nodes, expired (value 0) vs kept (value > now),
    // duplicate key allowed (the 2nd node repeats the 1st key in one arm).
    int bucket = 1;
    if (hash->mask == 3) bucket = 1;
    int chainLen = (int)st.range(0, 2);
    uint32_t dupArm = st.range(0, 2);
    for (int j = 0; j < chainLen; j++) {
        nodes[1 + j].key = (dupArm == 1 && j == 1) ? nodes[1].key : (uint32_t)(0x20 + j * 8 + bucket);
        nodes[1 + j].value = (st.range(0, 1) != 0) ? 0u : 0x7FFFFFFFu;
        nodes[1 + j].pNext = (j + 1 < chainLen) ? &nodes[2 + j] : NULL;
    }
    buckets[bucket] = (chainLen > 0) ? &nodes[1] : NULL;

    // run vs early-out gate
    *(uint32_t *)(tbl + 0x1c) = (st.range(0, 3) == 0) ? (now + 1u) : 0u;

    st.call<PurgeSeqIds_t>(tbl, now);

    st.ret(*(uint32_t *)(tbl + 0x1c));                    // run: now+interval; else as set
    st.ret((uint32_t)(uintptr_t)buckets[1]);              // bucket head after the sweep
    st.ret(nodes[1].key);                                 // recycled node key = pool link
    st.ret(*(uint32_t *)(tbl + 0x00));                    // pool head after the sweep
}

// ---- mock handler pool shared by the 0x004103e0 / 0x004104d0 gates ----
// The real handlers' HandlePacket (vtable +0x04) is thiscall with 5 stack args
// and pops them itself (dispatcher RET 0x10 with no ADD ESP: 0x004104ba). The
// counter slot is the handler's bHasUpdate dword (+0x04) in a compared st.buf.
static uint32_t g_c2HandleRet, g_c2HandleCalls, g_c2LastOpcode;
static int g_c2DtorCalls, g_c2UpdateCalls, g_c2FactA, g_c2FactB;
static uint32_t __attribute__((thiscall)) StMockHandleC2(
    void *pThis, void *pTransport, uint32_t *pDpidFrom, uint32_t *pDpidTo,
    uint32_t dwOpcode, void *pBody)
{
    (void)pTransport; (void)pDpidFrom; (void)pDpidTo; (void)pBody;
    ((CNetPacketHandlerSt *)pThis)->bHasUpdate++;
    g_c2HandleCalls++;
    g_c2LastOpcode = dwOpcode;
    return g_c2HandleRet;
}
// vtable +0x00 scalar deleting dtor (MSVC returns the this pointer; the CALL
// [EAX] site at 0x004106b5 ignores it): PUSH flags + thiscall -> RET 4.
static void *__attribute__((thiscall)) StMockDeletingDtorC2(void *pThis, uint32_t flags)
{
    (void)flags;
    g_c2DtorCalls++;
    return pThis;
}
// vtable +0x08 Update (thiscall {transport} RET 4, site CALL [EDX+8] 0x0041010a).
static void __attribute__((thiscall)) StMockUpdateC2(void *pThis, void *pTransport)
{
    (void)pThis; (void)pTransport;
    g_c2UpdateCalls++;
}

// CNetPacketDispatcher_DispatchSinglePacket (0x004103e0, thiscall ECX=self,
// stack {transport, pDpidFrom, pDpidTo, pPacketData}, RET 0x10; pack asm
// 0x004103e0..04cb THIS session). Covered: the reliable flag byte0>>7 with the
// 0x00415260 dup/ack gate (known-sender arms, reject 0x0041041c and fresh
// 0x00410428), the loopback dword opcode + body-at-0 (dpidFrom == 0), the
// unreliable byte opcode (AND 0x7f at 0x0041045d is the FULL dword AND 0xffffff7f
// - modelled), body offsets +5/+1/+0 (0x0041043d..4c), the binary search over
// the sorted 0xc-stride table (0x00410463..89 incl. count-1 < 0 -> JS, the
// JNC->>= / LEA +1/-1 halves) and the no-handler SETZ(dpid==0) exit (0x00410495).
// The 0x00415260 arms copy the arm-0 idiom of the existing 0x00415260 gate
// (static g_dupNodes for the hash chain - its inserted node's value is a FRESH
// timeGetTime and must stay non-compared; pool preloaded, nBlockCount 0 so no
// heap carve; nMaxAckBundles 0x10 + count <= 3 so the flush pair never runs).
// Case count 250, arms by index.
typedef uint32_t (__attribute__((thiscall)) *DispatchSingle_t)(
    CNetPacketDispatcherSt *, CNetTransportSt *, uint32_t *, uint32_t *, uint8_t *);
static void st_c2DispatcherFixture(re_st_ctx &st, CNetPacketDispatcherSt *disp,
                                   SNetHandlerEntrySt *entries, CNetPacketHandlerSt *handlers,
                                   CNetPacketHandlerVtblSt *vtables)
{
    int n = (int)st.range(0, 3);
    static const uint32_t kOps[3] = { 0x10, 0x20, 0x30 };
    for (int i = 0; i < 3; i++) {
        vtables[i].ScalarDeletingDtor = StMockDeletingDtorC2;   // not called by 0x03e0/0x04d0
        vtables[i].HandlePacket = StMockHandleC2;
        vtables[i].Update = StMockUpdateC2;                    // the 0x0040ffe0 update pass
        vtables[i].PreSendHook = StMockPreSendHook;            // not called here
        handlers[i].vtable = &vtables[i];
        handlers[i].bHasUpdate = (int32_t)st.range(0, 2);
        handlers[i].bHasPreSendHook = (int32_t)st.range(0, 1);
        handlers[i].bHasOtherHook = (int32_t)st.range(0, 1);
        entries[i].uWireOpcode = kOps[i];
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = &handlers[i];
    }
    disp->pArray = NULL;
    disp->pSortedTable = entries;
    disp->nSortedCount = n;
    disp->bNeedsRebuild = 0;
    disp->bHasPreSendHooks = 0;
    disp->bHasPostSendHooks = 0;
}

// build the known-sender 0x00415260 fixture inside the transport buffer +
// the bucket array parked in the packet buffer tail (pkt+96, 4 dwords).
static void st_c2DupFixture(re_st_ctx &st, CNetTransportSt *t, uint8_t *pkt,
                            uint32_t senderDpid, uint32_t seqId, int wantDup)
{
    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;
    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(7, 4 * sizeof(NetPlayerSlot));
    st.fill(slots, 4 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 4;
    for (int32_t i = 0; i < 4; i++) slots[i].dpid = 0x1000u + (uint32_t)i;
    (void)senderDpid;

    uint8_t *dup = (uint8_t *)t + 0x434;
    CFreeListPoolSt *pool = (CFreeListPoolSt *)(dup + 0x00);
    CHashTableMi *hash = (CHashTableMi *)(dup + 0x0c);
    *(uint32_t *)(dup + 0x18) = st.range(1, 100000);
    hash->nBuckets = 4;
    hash->mask = 0;

    CHashNodeMi **buckets = (CHashNodeMi **)(pkt + 96);
    hash->ppBuckets = buckets;
    for (int i = 0; i < 4; i++) buckets[i] = NULL;

    for (int i = 0; i < 8; i++) {
        g_dupNodes[i].key = 0;
        g_dupNodes[i].value = 0;
        g_dupNodes[i].pNext = NULL;
    }
    int32_t poolFree = wantDup ? 0 : 2;                   // fresh arm needs a pool node
    pool->pFreeHead = (poolFree > 0) ? (void *)&g_dupNodes[0] : NULL;
    for (int32_t i = 0; i < poolFree; i++) {
        g_dupNodes[i].key = (uint32_t)(uintptr_t)
            ((i + 1 < poolFree) ? (void *)&g_dupNodes[i + 1] : NULL);
    }
    pool->nBlockCount = 0;
    pool->pBlockArray = NULL;

    int32_t chainLen = wantDup ? 2 : 1;
    g_dupNodes[4].key = wantDup ? seqId : (seqId + 3);
    g_dupNodes[4].value = 0;
    g_dupNodes[4].pNext = &g_dupNodes[5];
    g_dupNodes[5].key = seqId + 7;
    g_dupNodes[5].value = 0;
    g_dupNodes[5].pNext = NULL;
    buckets[seqId % 4u] = (chainLen > 0) ? &g_dupNodes[4] : NULL;

    int32_t offset = 0 * 0x43;                            // ackRecords[0] (hitSlot 0)
    int16_t *pCount = (int16_t *)(t->pad_324 + (0x325 - 0x324) + offset);
    *pCount = (int16_t)st.range(0, 3);
    uint32_t *pSeqs = (uint32_t *)(t->pad_324 + (0x327 - 0x324) + offset);
    for (int i = 0; i < 16; i++) pSeqs[i] = 0x77000000u + (uint32_t)i;
    *(int32_t *)((uint8_t *)t + 0x430) = 0x10;            // nMaxAckBundles: never full
    table->count = 4;
}

RE_SELFTEST(0x004103e0, "CNetPacketDispatcher_DispatchSinglePacket", 250)
{
    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    CNetTransportSt *t = (CNetTransportSt *)st.buf(1, sizeof(CNetTransportSt));
    uint32_t *dpids = (uint32_t *)st.buf(2, 2 * sizeof(uint32_t));
    uint8_t *pkt = (uint8_t *)st.buf(3, 128);
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(4, 3 * sizeof(SNetHandlerEntrySt));
    CNetPacketHandlerSt *handlers = (CNetPacketHandlerSt *)st.buf(5, 3 * sizeof(CNetPacketHandlerSt));
    CNetPacketHandlerVtblSt *vtables = (CNetPacketHandlerVtblSt *)st.buf(6, 3 * sizeof(CNetPacketHandlerVtblSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    st.fill(t, sizeof(CNetTransportSt));
    st.fill(pkt, 128);

    st_c2DispatcherFixture(st, disp, entries, handlers, vtables);

    g_c2HandleRet = st.rand();
    g_c2HandleCalls = 0;
    g_c2LastOpcode = 0;

    int arm = (int)(st.index % 6);
    uint32_t seqId = st.range(1, 100000);
    if (arm <= 1) {
        dpids[0] = 0;                                     // loopback dword frame
        *(uint32_t *)pkt = (arm == 0) ? 0x20u : 0x55u;    // found / missing
    } else if (arm == 2 || arm == 5) {
        dpids[0] = 0x1000u + st.range(0, 3);              // unreliable byte frame
        pkt[0] = (uint8_t)((arm == 2) ? 0x30 : 0x40);     // found / (5: count 0)
        *(uint32_t *)(pkt + 1) = seqId;
    } else {
        dpids[0] = 0x1000u;                               // known sender
        st_c2DupFixture(st, t, pkt, 0x1000u, seqId, /*wantDup*/ arm == 3);
        pkt[0] = 0x80 | 0x10;                             // reliable, opcode 0x10
        *(uint32_t *)(pkt + 1) = seqId;                   // dup-check seqId
    }
    if (arm == 5) disp->nSortedCount = 0;
    dpids[1] = st.range(1, 50);

    st.ret(st.call<DispatchSingle_t>(disp, t, &dpids[0], &dpids[1], pkt));
    st.ret(g_c2HandleCalls);                              // 1 only when a handler matched
    st.ret(g_c2LastOpcode);
    st.ret(handlers[0].bHasUpdate);                       // per-handler counter (buf)
    st.ret(handlers[1].bHasUpdate);
    st.ret(handlers[2].bHasUpdate);
}

// CNetPacketDispatcher_DispatchCoalescedBundle (0x004104d0, thiscall ECX=self,
// stack {transport, pDpidFrom, pDpidTo, pPacketData}, RET 0x10; pack asm
// 0x004104d0..0655 THIS session). Covered: the bundle-header dup gate
// (0x00410508 0x00415260, reject -> return 1 at 0x00410527, fresh -> continue),
// the signed int16 count at [pkt+1] (CMP word / JLE at 0x0041052d, count 0 ->
// result 1), the sub-entry walk (sub-packet = entry+2 at 0x00410547, dword
// opcode + body-at-0 for dpidFrom 0, byte opcode + body+1 unreliable, the
// 0x00410574 gate where a dup sub-packet resets result to 1), the same binary
// search (0x004105bd..5e7) whose QUIRK the rebuild mirrors: EBX (= pDpidFrom)
// is clobbered as the table base inside the search and RELOADED from [ESP+0x28]
// at 0x004105e9/0x00410651 before the handler PUSH - if the reload were wrong,
// the handler's pDpidFrom arg would differ (the stub dereferences nothing, but
// the counter buffers pin the CALL count), entry step (MOVSX int16 at
// 0x0041061d) and count re-read (MOVSX word [pkt+1] at 0x00410620). Result =
// the LAST sub-packet's handler value / SETZ (0x004105f1..613).
// seqId note: the header dup-check dword is MOV ECX,[EDI+1] - it OVERLAPS the
// count word; seqId's low 16 bits therefore ARE the sub count.
RE_SELFTEST(0x004104d0, "CNetPacketDispatcher_DispatchCoalescedBundle", 250)
{
    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    CNetTransportSt *t = (CNetTransportSt *)st.buf(1, sizeof(CNetTransportSt));
    uint32_t *dpids = (uint32_t *)st.buf(2, 2 * sizeof(uint32_t));
    uint8_t *pkt = (uint8_t *)st.buf(3, 128);
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(4, 3 * sizeof(SNetHandlerEntrySt));
    CNetPacketHandlerSt *handlers = (CNetPacketHandlerSt *)st.buf(5, 3 * sizeof(CNetPacketHandlerSt));
    CNetPacketHandlerVtblSt *vtables = (CNetPacketHandlerVtblSt *)st.buf(6, 3 * sizeof(CNetPacketHandlerVtblSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    st.fill(t, sizeof(CNetTransportSt));
    st.fill(pkt, 128);

    st_c2DispatcherFixture(st, disp, entries, handlers, vtables);

    g_c2HandleRet = st.rand();
    g_c2HandleCalls = 0;
    g_c2LastOpcode = 0;

    int arm = (int)(st.index % 6);
    // the header dup-check dword is [pkt+1..4]; the fresh arm's sub-entry only
    // touches pkt+3..4, so seqId's low 16 bits ride the sub-count word and the
    // chain is parked on static g_dupNodes with an explicit key (below).
    uint32_t seqId = 0xABCD0000u | (uint32_t)(arm == 5 ? 1 : st.range(0, 2));

    if (arm == 3) {
        dpids[0] = 0x1000u;                               // header reliable + dup -> return 1
        st_c2DupFixture(st, t, pkt, 0x1000u, seqId, 1);
        pkt[0] = 0x80 | 0x10;
        *(uint32_t *)(pkt + 1) = seqId;                   // count = seqId & 0xffff here unused
    } else if (arm == 5) {
        dpids[0] = 0x1000u;                               // header reliable fresh, subs unreliable
        st_c2DupFixture(st, t, pkt, 0x1000u, seqId, 0);
        pkt[0] = 0x80 | 0x10;
        *(uint32_t *)(pkt + 1) = seqId;                   // count word = 1
        g_dupNodes[5].key = seqId + 0x13579;              // fresh (chain cannot hit)
        *(int16_t *)(pkt + 3) = 8;                        // entry step
        pkt[5] = 0x40;                                    // unreliable, no handler (0x40)
    } else {
        dpids[0] = (arm == 0 || arm == 2) ? 0u : 0x1000u + st.range(0, 3);
        int subCount = (arm == 0) ? 0 : (arm == 2 ? 2 : 1);
        *(int16_t *)(pkt + 1) = (int16_t)subCount;
        // dpid0 == 0 header reliability irrelevant; dpid != 0: byte0 without 0x80
        if (dpids[0] != 0) pkt[0] = 0x11;                 // unreliable header byte (never read else)
        for (int s = 0; s < subCount; s++) {
            int16_t *pSz = (int16_t *)(pkt + 3 + s * 8);
            *pSz = 8;
            uint8_t *sub = (uint8_t *)pSz + 2;
            if (dpids[0] == 0) {
                uint32_t op = (s == 0) ? 0x20u : 0x40u;   // first found, second missing
                *(uint32_t *)sub = op;
            } else {
                sub[0] = (s == 0) ? 0x30 : 0x40;          // byte opcode, unreliable
            }
        }
    }
    dpids[1] = st.range(1, 50);

    st.ret(st.call<DispatchSingle_t>(disp, t, &dpids[0], &dpids[1], pkt));
    st.ret(g_c2HandleCalls);
    st.ret(g_c2LastOpcode);
    st.ret(handlers[0].bHasUpdate);
    st.ret(handlers[1].bHasUpdate);
    st.ret(handlers[2].bHasUpdate);
}

// CNetPacketDispatcher_RebuildAndSortHandlerTable (0x00410660, thiscall
// ECX=self, bare RET; pack asm 0x00410660..07c3 THIS session). Covered: the
// pArray NULL / non-NULL table+count refresh (0x00410669..8b, refreshed again
// per destroy iteration at 0x00410696), the destroy pass (scalar deleting dtor
// CALL [obj vtable+0x00] with PUSH 1 at 0x004106b3 - a stub, not real delete -
// entry +0x08 NULLed and ALL same-factory entries cleared at 0x004106d6..f0),
// the qsort via CRT 0x00528530 with the original comparator 0x00407850 pushed
// as immediate (0x00410705..14 - the rebuilt body passes the rebuilt
// CNetHandlerEntry_Compare; same algorithm+comparator both sides), the
// instantiate + factory-sharing pass (0x0041072a..77c, factory via bare
// CALL [entry+4] ECX=leftover) and the hook-flag pass (0x0041078d..bb: reads
// [obj+8]/[obj+0xc] with NO NULL guard, breaks early once both flags set -
// +0x0c reset at 0x004107bb). Handler objects live in a file-scope static
// (not compared; stable addresses both sides) so factory results and dtor
// targets compare as pointers; their flag dwords are re-set per case.
static CNetPacketHandlerSt   g_c2ObjPool[6];
static CNetPacketHandlerVtblSt g_c2ObjVtbl;

static void *__attribute__((thiscall)) StMockFactoryC2A(void)
{
    return &g_c2ObjPool[g_c2FactA++ & 3];
}
static void *__attribute__((thiscall)) StMockFactoryC2B(void)
{
    return &g_c2ObjPool[4 + (g_c2FactB++ & 1)];
}

RE_SELFTEST(0x00410660, "CNetPacketDispatcher_RebuildAndSortHandlerTable", 200)
{
    typedef void (__attribute__((thiscall)) *Rebuild_t)(CNetPacketDispatcherSt *);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    CDynArraySt *arr = (CDynArraySt *)st.buf(1, sizeof(CDynArraySt));
    st.fill(arr, sizeof(CDynArraySt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(2, 4 * sizeof(SNetHandlerEntrySt));
    st.fill(entries, 4 * sizeof(SNetHandlerEntrySt));

    // static object pool: stable vtable + per-case hook flags
    g_c2ObjVtbl.ScalarDeletingDtor = StMockDeletingDtorC2;
    g_c2ObjVtbl.HandlePacket = StMockHandleC2;            // never reached inside 0x00410660
    g_c2ObjVtbl.Update = StMockUpdateC2;                  // never reached either
    g_c2ObjVtbl.PreSendHook = StMockPreSendHook;
    for (int i = 0; i < 6; i++) {
        g_c2ObjPool[i].vtable = &g_c2ObjVtbl;
        g_c2ObjPool[i].bHasUpdate = 0;
        g_c2ObjPool[i].bHasPreSendHook = (int32_t)st.range(0, 1);
        g_c2ObjPool[i].bHasOtherHook = (int32_t)st.range(0, 1);
    }
    g_c2DtorCalls = 0;
    g_c2FactA = 0;
    g_c2FactB = 0;

    int n = (int)st.range(0, 4);
    if (st.range(0, 3) == 0) {
        disp->pArray = NULL;                              // table NULL, count 0
        n = 0;
    } else {
        arr->pData = entries;
        arr->nCount = n;
        disp->pArray = arr;
    }
    // opcodes deliberately unsorted, duplicates included (qsort + sharing order)
    for (int i = 0; i < 4; i++) {
        entries[i].uWireOpcode = st.range(0, 3);
        entries[i].pfnFactory = (st.range(0, 1) != 0)
                                    ? (void *)&StMockFactoryC2A : (void *)&StMockFactoryC2B;
        entries[i].pHandlerObj = (st.range(0, 1) != 0)
                                    ? (void *)&g_c2ObjPool[st.range(0, 5)] : NULL;
    }
    for (int i = n; i < 4; i++) {                          // tail entries unused but compared
        entries[i].pfnFactory = NULL;
        entries[i].pHandlerObj = NULL;
    }
    disp->bNeedsRebuild = 1;
    disp->bHasPreSendHooks = (int32_t)st.range(0, 1);      // must be reset to 0/1 by the pass
    disp->bHasPostSendHooks = (int32_t)st.range(0, 1);

    st.call<Rebuild_t>(disp);

    st.ret((uint32_t)g_c2DtorCalls);
    st.ret((uint32_t)g_c2FactA);
    st.ret((uint32_t)g_c2FactB);
    st.ret((uint32_t)disp->bNeedsRebuild);                // 0 after 0x004107bb
    st.ret((uint32_t)disp->bHasPreSendHooks);
    st.ret((uint32_t)disp->bHasPostSendHooks);
    st.ret((uint32_t)(uintptr_t)disp->pSortedTable);
    st.ret((uint32_t)disp->nSortedCount);
    st.ret(entries[0].uWireOpcode);                       // sorted table contents
    st.ret((uint32_t)(uintptr_t)entries[0].pHandlerObj);  // factory/sharing results
    st.ret(entries[1].uWireOpcode);
    st.ret((uint32_t)(uintptr_t)entries[1].pHandlerObj);
}

// CNetTransport_UpdateAndDispatchQueues (0x0040ffe0, thiscall ECX=self, bare
// RET; pack asm 0x0040ffe0..01e9 THIS session). timeGetTime PINNED (4 CALLs
// via MOV EBX,[0x006007b0] + the callees). Arms (index % 8):
//   0  recursion guard > 0 -> return 0 (0x0040ffe6 JLE..RET, guard untouched)
//   1  ring 1..3 single packets (dpidFrom 0 = server dword frames; found /
//      missing handler), everything else gated off
//   2  like 1 + dispatcher bNeedsRebuild=1 with pArray NULL -> the inline
//      0x00410660 rebuild (0x0041006c/0x004100e9) zeroes table+count on both
//      passes, so every later pop dispatches into an empty table
//   3  keep-alive client path: timer +0x1c <= now (0x00407329), player-table
//      count 0 -> skip slot scan -> [EDI+0x30] = -1 (0x0040737c OR) ->
//      CALL 0x0040c060 whose mask [0x005422c4] is zeroed (0x00414650 returns
//      at 0x0041465a, no heap/DP); then +0x1c = pinned now + [EBP+0x18]
//   4  keep-alive with count 2 and dpidLocal = slots[h].dpid (h 0/1): hit at
//      0x004073fe -> LeaveCS -> g_5745b4/b8/bc AND maskTable[0x5423b8+h]
//      (all-zero ANDs stay zero) -> host 0x0040c0a0 for h==0 (mask
//      g_5745bc zero) / client for h==1; +0x30 = h
//   5  rate-gate ENTER (nBytesPerSec <= max, now >= backoff, backoff cleared
//      0x0041018e): all six flush callees run against EMPTY queues:
//      0x00411d80 loops count [self+0x14]=0 rounds, 0x00411120 retry head
//      NULL returns at 0x00411139, 0x00410b00 x3 head NULL (0x00410b18),
//      0x004114c0 bCoalesceEnabled 0 returns at 0x004114c9 (all gates re-read
//      from the rebuilt bodies in net_transport.cpp THIS session)
//   6  ring with one COALESCED bundle entry (dword opcode == wire[2] ->
//      0x004104d0 at 0x004100b1, else 0x004103e0 at 0x004100bf)
//   7  flush ENTER + the queue[2] head-expire loop (0x00410120..140, node
//      fully expired so FlushUnreliableSendQueue(3) - the SAME queue - finds
//      it empty after 0x004107d0 removed it) + a bundle entry
// Always gated off except where the arm says: stats dwNextUpdateTick
// (transport +0x194) = 0xFFFFFFFF -> 0x004101f0 early out (no time-write into
// the compared buffer); seqid +0x450 = 0xFFFFFFFF -> 0x00410290 early out
// (no heap); queues[0]/[1] heads NULL -> both 0x00410940 calls return 0;
// dwSendBackoffUntilTick (+0x1d8) = 0xFFFFFFFF -> JC 0x004101c8 skips the
// flush block on arms 1/2/3/4/6. CS at +0x204 (and the player-table CS at
// +0x34) use the static-init idiom (LockCount = -1), balanced Enter/Leave -
// session 363 proved the bytes identical. The lazy 0x00407520 arm is pinned
// off (g_bNetOpcodeTableInit_573d38 = 1, wire map = st.buf, the 0x00410da0
// gate idiom). Opcode frames keep dpidFrom == 0 so 0x00415260 is NEVER called.
typedef int (__attribute__((thiscall)) *UpdateQueues_t)(uint8_t *);
RE_SELFTEST(0x0040ffe0, "CNetTransport_UpdateAndDispatchQueues", 160)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x454);
    memset(self, 0, 0x454);
    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(1, sizeof(CNetPacketDispatcherSt));
    st.fill(disp, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(3, 3 * sizeof(SNetHandlerEntrySt));
    CNetPacketHandlerSt *handlers = (CNetPacketHandlerSt *)st.buf(4, 3 * sizeof(CNetPacketHandlerSt));
    CNetPacketHandlerVtblSt *vtables = (CNetPacketHandlerVtblSt *)st.buf(5, 3 * sizeof(CNetPacketHandlerVtblSt));
    uint8_t *ring = (uint8_t *)st.buf(6, 512);
    st.fill(ring, 512);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100);       // wire map + slot array tail
    st.fill(wire, 0x100);

    wire[2] = 0x7e;
    g_abyWireOpcodeTable_573d3c = wire;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_5745b4 = 0; g_5745b8 = 0; g_5745bc = 0;
    *(uint32_t *)(uintptr_t)0x005422c4 = 0;            // client keep-alive mask

    st_c2DispatcherFixture(st, disp, entries, handlers, vtables);
    *(uint32_t *)(self + 0x08c) = (uint32_t)(uintptr_t)disp;

    g_c2HandleRet = st.rand();
    g_c2HandleCalls = 0;
    g_c2LastOpcode = 0;

    uint32_t now = ST_NT_FIXED_NOW;
    int arm = (int)(st.index % 8);

    // CS static-init at transport +0x34 (player table) and +0x204 (recv queue)
    memset(self + 0x034, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(self + 0x034))->LockCount = -1;
    memset(self + 0x204, 0, sizeof(CRITICAL_SECTION));
    ((CRITICAL_SECTION *)(self + 0x204))->LockCount = -1;

    *(uint32_t *)(self + 0x194) = 0xFFFFFFFFu;         // stats early out
    *(uint32_t *)(self + 0x450) = 0xFFFFFFFFu;         // seqid purge early out (no heap)

    // ring: entries laid upward, u16 size AT THE END of each entry ([head-2])
    int nRing = 0;
    if (arm >= 1 && arm != 3 && arm != 4 && arm != 5) nRing = 1 + (int)st.range(0, 2);
    if (arm == 3 || arm == 4) nRing = (int)st.range(0, 2);   // 0..2 plain singles
    int off = 0;
    int nBundle = (arm == 6 || arm == 7) ? 1 : 0;
    for (int i = 0; i < nRing; i++) {
        bool bundle = (i + 1 == nRing && nBundle != 0);
        *(uint32_t *)(ring + off + 4) = st.rand();     // dpidTo (arg pointer target)
        if (bundle) {
            // a bundle the dispatcher routes to 0x004104d0 arrives as a BYTE
            // frame: dpidFrom != 0, payload[0] = 0x7e (>>7 = 0, unreliable),
            // [payload+1] = signed sub count, subs at payload+3
            *(uint32_t *)(ring + off + 0) = 0x1000u + st.range(0, 3);
            ring[off + 8] = 0x7e;
            *(int16_t *)(ring + off + 9) = 1;          // [pkt+1] sub count
            *(int16_t *)(ring + off + 11) = 8;         // sub-entry step
            ring[off + 13] = (uint8_t)(st.range(0, 1) ? 0x30 : 0x40); // sub byte opcode
            *(uint16_t *)(ring + off + 22) = 0x18;     // entry size at the END
            off += 0x18;
        } else {
            *(uint32_t *)(ring + off + 0) = 0;         // dpidFrom 0 (server dword frame)
            uint32_t op = (st.range(0, 2) == 0) ? 0x55u
                                                : (st.range(0, 1) ? 0x10u : 0x20u);
            *(uint32_t *)(ring + off + 8) = op;        // payload dword opcode
            *(uint16_t *)(ring + off + 14) = 0x10;
            off += 0x10;
        }
    }
    *(int32_t *)(self + 0x1e4) = (int32_t)(uintptr_t)(ring + off);   // head
    *(int32_t *)(self + 0x1ec) = nRing;
    *(int32_t *)(self + 0x1f0) = off;

    if (arm == 0) {
        *(int32_t *)(self + 0x1dc) = (int32_t)st.range(1, 5);
    } else {
        *(int32_t *)(self + 0x1dc) = 0;
        if (arm == 2) disp->bNeedsRebuild = 1;         // pArray NULL -> fast rebuild
    }

    // keep-alive timer +0x68/+0x6c/+0x70 (block +0x54: +0x14/+0x18/+0x1c)
    *(uint32_t *)(self + 0x068) = st.range(1, 5000);
    *(uint32_t *)(self + 0x06c) = st.range(1, 5000);
    *(uint32_t *)(self + 0x070) = (arm == 3 || arm == 4) ? st.range(0, now) : 0xFFFFFFFFu;
    if (arm == 4) {
        NetPlayerSlot *slots = (NetPlayerSlot *)(wire + 0x80);   // [EDI+0x0c]
        *(uint32_t *)(self + 0x00c) = (uint32_t)(uintptr_t)slots;
        for (int i = 0; i < 4; i++) slots[i].dpid = 0x1000u + (uint32_t)i;
        *(int32_t *)(self + 0x014) = 2;                            // scan bound
        *(uint32_t *)(self + 0x02c) = 0x1000u + st.range(0, 1);    // dpidLocal hit slot 0/1
    }

    // rate gate + flush arms
    *(uint32_t *)(self + 0x1d4) = (arm == 5 || arm == 7) ? 0xFFFFFFFFu : st.range(0, 100);
    *(uint32_t *)(self + 0x19c) = st.range(0, 50);                 // nBytesPerSec
    *(uint32_t *)(self + 0x1d8) = (arm == 5 || arm == 7) ? st.range(0, now) : 0xFFFFFFFFu;

    // queue[2] head-expire node for arm 7 (fully expired so the later
    // FlushUnreliableSendQueue(3) sees the queue empty) - parked in the ring buf
    SNetUnreliableQueueNodeSt *hn = NULL;
    if (arm == 7) {
        hn = (SNetUnreliableQueueNodeSt *)(ring + 480);
        st.fill(hn, sizeof(SNetUnreliableQueueNodeSt));
        hn->pPrev = NULL;
        hn->pNext = NULL;
        hn->dwExpireTick = st.range(0, now);           // expired (pinned now)
        hn->pPacketBlock = NULL;
        *(SNetUnreliableQueueNodeSt **)(self + 0x24c) = hn;
        *(SNetUnreliableQueueNodeSt **)(self + 0x250) = hn;
    }

    st_ntPinTime();
    st.ret(st.call<UpdateQueues_t>(self));             // dispatched count (0 for guard)
    st_ntRestoreTime();

    st.ret((uint32_t)*(int32_t *)(self + 0x1dc));      // guard back to its entry value
    st.ret((uint32_t)*(int32_t *)(self + 0x1ec));      // 0 after the drain
    st.ret((uint32_t)(*(int32_t *)(self + 0x1e4) - (int32_t)(uintptr_t)ring)); // head drift
    st.ret((uint32_t)*(int32_t *)(self + 0x1f0));      // bytes drained
    st.ret((uint32_t)*(uint32_t *)(self + 0x070));     // keep-alive next tick
    st.ret((uint32_t)*(int32_t *)(self + 0x030));      // keep-alive slot idx / -1
    st.ret(g_c2HandleCalls);
    st.ret((uint32_t)*(SNetUnreliableQueueNodeSt **)(self + 0x24c) != 0 ? 1u : 0u);
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(self + 0x230));  // pool head (node recycled)
    (void)hn;
}

// CNetTransport_PurgeExpiredUnreliableQueues (0x00410940, thiscall ECX=self,
// stack {nPriority 1..3}, RET 4; pack asm 0x00410940..0a0f THIS session).
// timeGetTime is PINNED (st_ntPinTime: fixed now 0x11223344) so expire
// comparisons around now are armable. Covered: queue index math [EDI+p*8+0x234]
// (p-1 -> unreliableQueues[p-1]), the head-driven loop (JA exit at 0x00410973
// as SOON as a head is unexpired - it never skips a middle node), the
// prev/next + head/tail unlink quads (0x00410979..b2), the refcount DEC word
// [block+2] with the SIGNED >0 skip of the 0x00410a20 free (0x004109c2..c6;
// refcount set >= 2 here - the <=0 free branch is covered by the 0x00410a20
// and 0x004107d0 gates, the packet-heap fixture there pins the block records),
// the 0x00419cb0 entry scalar dtor (PUSH 0/thiscall, same as the 0x004107d0
// gate), the pool push onto +0x230 (node pNext dword becomes the free link),
// the purge count in the E-0x4 arg-slot reuse (0x0041094d/09f9: the stack arg
// itself is the counter!) and the head re-read per round (0x004109f2).
RE_SELFTEST(0x00410940, "CNetTransport_PurgeExpiredUnreliableQueues", 250)
{
    typedef int (__attribute__((thiscall)) *PurgeQueues_t)(CNetTransportSt *, uint32_t);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    st.fill(t, sizeof(CNetTransportSt));
    SNetUnreliableQueueNodeSt *nodes =
        (SNetUnreliableQueueNodeSt *)st.buf(1, 3 * sizeof(SNetUnreliableQueueNodeSt));
    st.fill(nodes, 3 * sizeof(SNetUnreliableQueueNodeSt));

    // packet blocks: ONE per node (a shared block would be DECed twice by two
    // purged nodes and reach the 0x00410a20 free - that faulted the heap walk at
    // 0x00410a38 on the first run of this gate); refcount >= 2 so the signed
    // 0x004109c2 test never lets DEC reach the free either way.
    uint8_t *blk = (uint8_t *)st.buf(2, 3 * 8);
    st.fill(blk, 3 * 8);

    int prio = (int)st.range(1, 3);
    SNetQueueListSt *q = &t->unreliableQueues[prio - 1];

    // chain of 0..3 nodes head->tail, all expire decided against the FIXED now
    int chainLen = (int)st.range(0, 3);
    int expiredRun = (int)st.range(0, 3);                 // how many head nodes expire
    uint32_t now = ST_NT_FIXED_NOW;
    for (int i = 0; i < chainLen; i++) {
        bool expired = (i < expiredRun);
        nodes[i].dwExpireTick = expired ? st.range(0, now) : st.range(now + 1, 0xFFFFFFF0u);
        nodes[i].pNext = (i + 1 < chainLen) ? &nodes[i + 1] : NULL;
        nodes[i].pPrev = (i > 0) ? &nodes[i - 1] : NULL;
        nodes[i].bIsDirectDPID = (int32_t)st.range(0, 1);
        nodes[i].dwTarget = st.rand();
        nodes[i].pPacketBlock = (st.range(0, 1) != 0)
                                    ? (SNetPacketHeaderSt *)(blk + i * 8) : NULL;
        if (nodes[i].pPacketBlock) *(int16_t *)(blk + i * 8 + 2) = (int16_t)st.range(2, 9);
    }
    q->pHead = (chainLen > 0) ? &nodes[0] : NULL;
    q->pTail = (chainLen > 0) ? &nodes[chainLen - 1] : NULL;
    // other queues stay NULL (st.fill) - loop bound is only this queue
    t->freeListUnreliableNodes.pFreeHead = NULL;
    t->freeListUnreliableNodes.nBlockCount = 0;
    t->freeListUnreliableNodes.pBlockArray = NULL;

    st_ntPinTime();
    st.ret(st.call<PurgeQueues_t>(t, (uint32_t)prio));    // purged count (0x00410a06)
    st_ntRestoreTime();
    st.ret((uint32_t)(int16_t)*(int16_t *)(blk + 2));     // DECed refcount (or random)
    st.ret((uint32_t)(uintptr_t)q->pHead);                // head after the sweep
    st.ret((uint32_t)(uintptr_t)t->freeListUnreliableNodes.pFreeHead);
    st.ret(nodes[0].pNext ? 1u : 0u);                     // recycle wrote node +0x00
}

// =========================================================================
// 136c chunk 3 (session 365): 0x00410b00, 0x00411000, 0x00411060, 0x00411120,
// 0x004114c0, 0x00411740, 0x00411b60, 0x00411d80. All asm quoted below comes
// from the pack dumps read IN FULL this session.
//
// The 0x00410b00 "NOT TESTABLE per P119k" claim (file line ~493: "needs
// IDirectPlay3A Send/GetPlayerCaps and the LIVE packet heap") is REVERSED:
// the DP calls mock on the g_dpVtbl5260 pool and the free path uses the same
// static heap fixture as the 0x004107d0 gate. SendRaw 0x00411b60 likewise
// loses its P120b "NO gate - live DirectPlay session" verdict.
//
// Shared arm conventions for this block (from the pack asm):
// - player table at transport +4: slots ptr +0x0c, count +0x14, dpidLocal
//   +0x2c, localSlot +0x30, CS +0x34 (static-init idiom LockCount = -1);
// - DP object at transport +0x88 = &g_dpObj5260 (27-slot vtable: Send +0x68,
//   GetPlayerCaps +0x4c), dispatcher at +0x8c;
// - wire map pinned (g_bNetOpcodeTableInit_573d38 = 1,
//   g_abyWireOpcodeTable_573d3c = st.buf) so 0x00407520 never runs (heap);
// - backoff arm: [self+0x1d0] = 0x7FFFFFFF and hr != 0x8877010e everywhere
//   the timeGetTime IAT is NOT pinned (0x00410b00/-1740/-1b60/-1d80); the
//   0x00411120/0x004114c0 gates pin the time (unconditional entry CALLs),
//   so hr 0x8877010e is armable there and the +0x1d8 write is a constant;
// - hr < 0 with NO other drop code in the GUARANTEED branch of 0x00411120
//   spins forever (0x00411312 JZ 0x004114a2 without advancing EBP - quirk 2,
//   mirrored in the rebuild): guaranteed-mode hr is restricted to
//   >= 0, 0x80070057, 0x88770096 (and 0x8877010e only because it takes the
//   E_INVALIDARG... no: BUSY is NOT a drop code - see the kHr note below).
// =========================================================================

// hr picker for the mock Send (stdcall stubs StTest_DPSend reuse the existing
// g_dpSendHr / g_dpCapsHr / g_dpSendCalls / g_dpCapsCalls capture variables;
// they are DLL-side statics re-zeroed per case by each body below).
static uint32_t st_ntPickSendHr(re_st_ctx &st, bool allowBusy)
{
    uint32_t sel = st.range(0, allowBusy ? 4u : 3u);
    switch (sel) {
        case 0: return (uint32_t)st.range(0, 0x7FFFFFFE);  // success (hr >= 0, below threshold)
        case 1: return 0x80070057u;                        // E_INVALIDARG drop
        case 2: return 0x88770096u;                        // DPERR drop
        case 3: return 0xFFFFFFD4u;                        // other failure (E_FAIL)
        default: return 0x8877010eu;                       // DPERR_BUSY (pinned-time arms only)
    }
}

// NOTE: 0x8877010e is not a drop code - in a GUARANTEED-mode 0x00411120 case it
// would spin forever, so allowBusy is false there.

// CNetPacketDispatcher_InstantiateHandlerAt (0x00411000, thiscall ECX=self,
// stack {index}, RET 4; pack asm 0x00411000..05c THIS session): entry =
// table[idx] (stride 0xc); obj [+8] != 0 -> return (00411019); else bare
// CALL [entry+4] with ECX = 0 (the TEST consumed the load - pack 00411014/1b)
// and table[idx]+8 = result (table RELOADED from [ESI+4] at 0041101e);
// j = idx+1; j >= [ESI+8] return (0041102d); loop: same [+4] factory ->
// copy [+8] (00411045..49). Factory mocks return FIXED pointers (no counter)
// so both sides get identical table values.
static CNetPacketHandlerSt g_factObjH1, g_factObjH2, g_preObjH;
static void *__attribute__((thiscall)) StMockFactoryH1(void) { return &g_factObjH1; }
static void *__attribute__((thiscall)) StMockFactoryH2(void) { return &g_factObjH2; }

typedef void (__attribute__((thiscall)) *InstantiateAt_t)(CNetPacketDispatcherSt *, int32_t);
RE_SELFTEST(0x00411000, "CNetPacketDispatcher_InstantiateHandlerAt", 250)
{
    CNetPacketDispatcherSt *disp =
        (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *entries =
        (SNetHandlerEntrySt *)st.buf(1, 6 * sizeof(SNetHandlerEntrySt));
    memset(entries, 0, 6 * sizeof(SNetHandlerEntrySt));

    for (int i = 0; i < 6; i++) {
        entries[i].pfnFactory = (st.range(0, 1) != 0)
                                    ? (void *)&StMockFactoryH1 : (void *)&StMockFactoryH2;
        entries[i].pHandlerObj = (st.range(0, 3) == 0) ? (void *)&g_preObjH : NULL;
    }
    disp->pSortedTable = entries;
    disp->nSortedCount = (int32_t)st.range(0, 5);
    int32_t idx = (int32_t)st.range(0, 5);

    st.call<InstantiateAt_t>(disp, idx);

    for (int i = 0; i < 6; i++)
        st.ret((uint32_t)(uintptr_t)entries[i].pHandlerObj);
    st.ret((uint32_t)disp->nSortedCount);                  // untouched (no count write here)
}

// CNetPacketDispatcher_DestroyHandlerAt (0x00411060, thiscall ECX=self,
// stack {index}, RET 4; pack asm 0x00411060..0d2 THIS session): pSortedTable
// = pArray ? pArray->pData : NULL (00411068..76, STORED to [ESI+4]); NULL ->
// return. entry = table[idx]; [+8] NULL -> return (0041108b). CALL [[obj]]
// PUSH 1 = scalar deleting dtor (0041108d..91); table[idx]+8 = 0 (00411096);
// nSortedCount = pArray ? pArray->nCount : 0 (0041109a..ab); <=0 return
// (JLE 004110ae); loop j < count: SAME [+4] factory (re-read [ESI+4] per
// round) -> [+8] = 0. Mock dtor counts into the compared handler object.
static void *__attribute__((thiscall)) StMockDtorH1(void *pThis, uint32_t flags)
{
    (void)flags;
    ((CNetPacketHandlerSt *)pThis)->bHasUpdate++;
    return pThis;
}

typedef void (__attribute__((thiscall)) *DestroyAt_t)(CNetPacketDispatcherSt *, int32_t);
RE_SELFTEST(0x00411060, "CNetPacketDispatcher_DestroyHandlerAt", 250)
{
    CNetPacketDispatcherSt *disp =
        (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));
    CDynArraySt *arr = (CDynArraySt *)st.buf(1, sizeof(CDynArraySt));
    memset(arr, 0, sizeof(CDynArraySt));
    SNetHandlerEntrySt *entries =
        (SNetHandlerEntrySt *)st.buf(2, 6 * sizeof(SNetHandlerEntrySt));
    memset(entries, 0, 6 * sizeof(SNetHandlerEntrySt));
    CNetPacketHandlerSt *handlers =
        (CNetPacketHandlerSt *)st.buf(3, 3 * sizeof(CNetPacketHandlerSt));
    memset(handlers, 0, 3 * sizeof(CNetPacketHandlerSt));
    CNetPacketHandlerVtblSt *vtables =
        (CNetPacketHandlerVtblSt *)st.buf(4, 3 * sizeof(CNetPacketHandlerVtblSt));
    memset(vtables, 0, 3 * sizeof(CNetPacketHandlerVtblSt));

    uint32_t arrArm = st.range(0, 2);                      // 0 pArray NULL, 1 pData NULL, 2 live
    int32_t nCount = (int32_t)st.range(0, 6);
    for (int i = 0; i < 3; i++) {
        vtables[i].ScalarDeletingDtor = StMockDtorH1;
        handlers[i].vtable = &vtables[i];
    }
    for (int i = 0; i < 6; i++) {
        entries[i].pfnFactory = (st.range(0, 1) != 0)
                                    ? (void *)&StMockFactoryH1 : (void *)&StMockFactoryH2;
        int o = (int)st.range(0, 3);                       // 0 NULL, else handler 0..2
        entries[i].pHandlerObj = (o == 0) ? NULL : (void *)&handlers[(o - 1) % 3];
    }
    arr->pData = (arrArm == 2) ? (void *)entries : NULL;
    arr->nCount = nCount;
    disp->pArray = (arrArm == 0) ? NULL : arr;
    disp->pSortedTable = (SNetHandlerEntrySt *)0xA5A5A5A5; // MUST be reloaded from pArray
    disp->nSortedCount = 0x5A5A;                           // MUST be reloaded from pArray
    int32_t idx = (int32_t)st.range(0, 5);

    st.call<DestroyAt_t>(disp, idx);

    for (int i = 0; i < 6; i++)
        st.ret((uint32_t)(uintptr_t)entries[i].pHandlerObj);
    for (int i = 0; i < 3; i++)
        st.ret((uint32_t)handlers[i].bHasUpdate);          // dtor count per handler
    st.ret((uint32_t)disp->nSortedCount);                  // 0 or arr->nCount
    st.ret((uint32_t)(uintptr_t)disp->pSortedTable);       // entries / NULL
}

// CNetPacketDispatcher hook + wire fixture shared by the send gates below:
// returns the packed buffer (disp | entries | handlers | vtables) laid out by
// the caller. bHooks decides whether [disp+0x10] (the gate named
// bHasPreSendHooks in the rebuild) arms the hook walkers.
struct StSendFixtures {
    CNetPacketDispatcherSt *disp;
    SNetHandlerEntrySt     *entries;
    CNetPacketHandlerSt    *handlers;
    CNetPacketHandlerVtblSt *vtables;
    uint8_t *wire;
    NetPlayerSlot *slots;
    SCoalesceSendBuffer *cbuf;      // transport overlay +0x26c
    uint8_t *backing;               // coalesce data backing
    uint8_t *hdrs;                  // per-buffer bundle header backing (5 x 8)
};

static void st_ntSendFixturesInit(re_st_ctx &st, StSendFixtures &f, void *packed,
                                  uint8_t *wireAndSlots, uint8_t *backing, uint8_t *hdrs,
                                  bool withDisp)
{
    f.disp     = (CNetPacketDispatcherSt *)packed;
    f.entries  = (SNetHandlerEntrySt   *)((uint8_t *)packed + 0x18);
    f.handlers = (CNetPacketHandlerSt  *)((uint8_t *)packed + 0x18 + 3 * 0x0c);
    f.vtables  = (CNetPacketHandlerVtblSt *)((uint8_t *)f.handlers + 3 * 0x10);
    memset(packed, 0, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    f.wire = wireAndSlots;
    f.slots = (NetPlayerSlot *)(wireAndSlots + 0x80);
    f.backing = backing;
    f.hdrs = hdrs;

    f.wire[2] = 0x7e;                       // coalesce bundle marker
    f.wire[3] = 0x20;                       // ack single opcode (hits entry[1])
    g_abyWireOpcodeTable_573d3c = f.wire;
    g_bNetOpcodeTableInit_573d38 = 1;
    g_5745b4 = 0xFFFFFFFFu; g_5745b8 = 0xFFFFFFFFu; g_5745bc = 0xFFFFFFFFu;

    for (int i = 0; i < 3; i++) {
        f.vtables[i].ScalarDeletingDtor = StMockDtorH1;
        f.vtables[i].HandlePacket = StMockHandleC2;
        f.vtables[i].Update = StMockUpdateC2;
        f.vtables[i].PreSendHook = StMockPostSendHook;   // +0x0c used by BOTH hook walkers
        f.handlers[i].vtable = &f.vtables[i];
        f.handlers[i].bHasUpdate = 0;                    // doubles as the hook call counter
        f.handlers[i].bHasPreSendHook = (int32_t)st.range(0, 1);  // walker +0x08 gate
        f.entries[i].uWireOpcode = 0x10u + 0x10u * (uint32_t)i;   // 0x10/0x20/0x30 sorted
        f.entries[i].pfnFactory = NULL;
        f.entries[i].pHandlerObj = &f.handlers[i];
    }
    f.disp->pArray = NULL;
    f.disp->pSortedTable = withDisp ? f.entries : NULL;
    f.disp->nSortedCount = (withDisp && st.range(0, 1)) ? 3 : 0;
    f.disp->bNeedsRebuild = 0;
    f.disp->bHasPreSendHooks = withDisp ? (int32_t)st.range(0, 1) : 0;
    f.disp->bHasPostSendHooks = 0;

    for (int i = 0; i < 4; i++)
        f.slots[i].dpid = (i == 3) ? 0u : (0x1000u + (uint32_t)i);
}

// CNetTransport_CoalesceOrSendUnreliable (0x00411740, thiscall ECX=self,
// stack {nPlayerSlot, pData, nDataSize}, RET 0xc; pack asm 0x00411740..01e9
// THIS session). Arms (index % 6):
//   0 coalesce ON, slot -1 -> buffers[0] (+0x26c): the 0x00411775..c0 append
//     (entry = size+2 SIGNED fits / no-fit -> RET 0, count word [hdr+1] INC,
//     len word at pBuffer+nOffset, REP MOVSD/MOVSB copy, nOffset/nRemaining
//     update). wire[2] deliberately never equals the byte opcodes below.
//   1 coalesce ON slot 0..3, no-fit forced (nRemaining small) -> return 0
//   2 coalesce OFF, slot -1 -> dpidTo 0, HAS target -> hook path (dispatcher
//     may be NULL: the 0x0041181e gate) + DP Send (success or the drop codes;
//     other hr<0 -> return 0) + the >=0 stats trio (+0x148/+0x150/+0x1c8)
//   3 coalesce OFF, slot 0..3 with dpid 0 (slot 3) -> return 1 WITHOUT send
//     (0x00411807 JZ 0x0041199b - the "dead target" quirk, session 358 family)
//   4 coalesce OFF, slot 0..2 known dpid -> Send + hr<0 -> GetPlayerCaps +
//     the INLINED slot scan (0x004118e2..0x00411913: scan under CS, hit ->
//     LeaveCS at 0x004119aa, miss -> Leave + OR EDI,-1) + 0x00404960 +
//     RemovePlayerByDPID 0x00413120 on the nSlot==0/(local==0&&nSlot>=0) rule
//   5 coalesce OFF, hook path with dispatcher + handlers: opcode == wire[2]
//     (bundle walker 0x00411a60 walks [pkt+1] count; entry step 8, sub body
//     at +3) or single (0x004119c0); dpidFrom (t+0x2c) == 0 selects the
//     dword frame. The StMockPostSendHook XOR of the body byte pins the
//     payload offset the walkers pass.
// Backoff is gated OFF ([+0x1d0] = 0x7FFFFFFF, hr != BUSY) -> no timeGetTime.
typedef int (__attribute__((thiscall)) *CoalesceOrSend_t)(
    CNetTransportSt *, int32_t, void *, int32_t);
RE_SELFTEST(0x00411740, "CNetTransport_CoalesceOrSendUnreliable", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *packed = (uint8_t *)st.buf(1, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *pkt = (uint8_t *)st.buf(2, 128); memset(pkt, 0, 128);
    uint8_t *src = (uint8_t *)st.buf(4, 256); st.fill(src, 256);
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);

    StSendFixtures f;
    int arm = (int)(st.index % 6);
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, arm != 2);

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;
    table->count = 4;
    table->localDpid = (arm == 5 && st.range(0, 1)) ? 0u : 0x1000u + (uint32_t)st.range(0, 2);
    table->localSlot = (int32_t)st.range(0, 4) - 1;                     // -1..3
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    t->bCoalesceEnabled = (arm <= 1) ? 1 : 0;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    for (int i = 0; i < 5; i++) {
        f.cbuf = (SCoalesceSendBuffer *)((uint8_t *)t + 0x26c + (uintptr_t)i * 0x20);
        f.cbuf->pBuffer = backing;
        f.cbuf->pBundleHdr = hdrs + i * 8;
        f.cbuf->nCapacity = 1024;
        f.cbuf->nOffset = (int32_t)st.range(0, 64);
        f.cbuf->nRemaining = (arm == 1 || st.range(0, 3) == 0)
                                 ? (int32_t)st.range(0, 4) : (int32_t)st.range(8, 600);
    }

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    g_dpSendHr = (arm <= 1 || arm == 3) ? 0u : st_ntPickSendHr(st, false);
    g_dpCapsHr = (arm == 4) ? 1u : (uint32_t)(st.range(0, 1) ? 1u : 0u);
    g_dpSendCalls = 0; g_dpCapsCalls = 0;
    *(uint32_t *)((uint8_t *)t + 0x1d0) = 0x7FFFFFFFu;     // no backoff time-write

    int32_t slot = (arm == 0 || arm == 2 || arm == 5) ? -1
                 : (arm == 3 ? 3 : (int32_t)st.range(0, 2));
    int32_t size = (int32_t)st.range(0, 40);

    // frame header for the hook path / pre-send gate payload view
    bool bundle = (arm == 5 && st.range(0, 1) != 0);
    if (table->localDpid == 0) {
        *(uint32_t *)src = bundle ? 0x7eu : 0x10u + 0x10u * (uint32_t)st.range(0, 2);
    } else {
        src[0] = (uint8_t)(bundle ? 0x7e : 0x10 + 0x10 * (int)st.range(0, 2));
        if (bundle) { *(int16_t *)(src + 1) = 1; *(int16_t *)(src + 3) = 8; src[5] = 0x20; }
    }

    st.ret(st.call<CoalesceOrSend_t>(t, slot, src, size));
    st.ret((uint32_t)g_dpSendCalls);
    st.ret((uint32_t)g_dpCapsCalls);
    st.ret((uint32_t)f.handlers[0].bHasUpdate);            // hook walker calls
    st.ret((uint32_t)f.handlers[1].bHasUpdate);
    st.ret((uint32_t)f.handlers[2].bHasUpdate);
    st.ret((uint32_t)*(uint32_t *)((uint8_t *)t + 0x148)); // nPacketsSent
    st.ret((uint32_t)*(uint32_t *)((uint8_t *)t + 0x1d8)); // backoff sentinel (never written)
}

// CNetTransport_DirectPlaySendRaw (0x00411b60, thiscall ECX=self, stack
// {dpidTo, pData, nSize, dwFlags}, RET 0x10; pack asm 0x00411b60..1d6c THIS
// session). The pre-send-gate hook path (dispatcher +0x10) computes the
// opcode from dpidFrom (t+0x2c): dpidFrom == 0 -> DWORD [data], else BYTE
// [data] & 0x7f (AND 0xffffff7f at 0x00411ba5), compares to wire[2].
// The hr<0 ladder: CALL [ECX+0x4c] GetPlayerCaps(hr != 0) -> INLINE scan of
// pSlots under CS (key = the dpidTo ARG slot, 0x00411c64) -> nSlot; then
// (0x00411c82): nSlot == 0 -> remove; nLocal (+0x30) >= 0 -> straight rule
// check; nLocal < 0 -> dpidLocal (+0x2c) != 0 -> FindSlotByDPID 0x00406310
// on &+0x2c, store result into +0x30 EVEN IF < 0 (0x00411ca1), >= 0 -> AND
// the mask table [0x005423b8] into g_5745b4/b8/bc (0x00411ca6..d1); re-read
// +0x30 -> remove iff nLocal == 0 && nSlot >= 0. Drop codes
// 0x80070057/0x88770096 return 1; other hr<0 return 0.
typedef int32_t (__attribute__((thiscall)) *SendRaw_t)(
    CNetTransportSt *, uint32_t, void *, int32_t, uint32_t);
RE_SELFTEST(0x00411b60, "CNetTransport_DirectPlaySendRaw", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *packed = (uint8_t *)st.buf(1, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *src = (uint8_t *)st.buf(4, 256); st.fill(src, 256);
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);

    StSendFixtures f;
    int arm = (int)(st.index % 5);
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, true);

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;
    table->count = (st.index % 8 == 7) ? 0 : 4;            // nMax <= 0 scan arm
    // dpidTo under test: slot0 (nSlot==0 -> remove), slot2 (nSlot==2), or an
    // unknown dpid (nSlot -1 after the scan)
    uint32_t dpidTo;
    if (arm == 0)      dpidTo = 0x1000u;                   // nSlot 0
    else if (arm == 1) dpidTo = 0x1002u;                   // nSlot 2
    else if (arm == 2) dpidTo = 0x77777777u;               // scan miss -> -1
    else               dpidTo = 0u;                        // dpid 0: no slot holds 0
    table->localDpid = (arm == 4 && st.range(0, 1)) ? 0u : 0x1000u + (uint32_t)st.range(0, 2);
    table->localSlot = (int32_t)st.range(0, 4) - 1;                     // -1..3
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    // the ladder only matters on hr < 0: force it there, randomise elsewhere
    bool forceHrNeg = (st.index % 2 == 0);
    g_dpSendHr = forceHrNeg ? (st.index % 4 == 1 ? 0x88770096u : 0xFFFFFFD4u)
                            : st_ntPickSendHr(st, false);
    g_dpCapsHr = 1u;
    g_dpSendCalls = 0; g_dpCapsCalls = 0;
    *(uint32_t *)((uint8_t *)t + 0x1d0) = 0x7FFFFFFFu;

    bool bundle = (st.range(0, 1) != 0);
    if (table->localDpid == 0) {
        *(uint32_t *)src = bundle ? 0x7eu : 0x10u;
    } else {
        src[0] = (uint8_t)(bundle ? 0x7e : 0x10);
        if (bundle) { *(int16_t *)(src + 1) = 1; *(int16_t *)(src + 3) = 8; src[5] = 0x10; }
    }

    st.ret(st.call<SendRaw_t>(t, dpidTo, src, (int32_t)st.range(1, 40), 4u));
    st.ret((uint32_t)g_dpSendCalls);
    st.ret((uint32_t)g_dpCapsCalls);
    // g_5745b4/b8/bc are .data globals: compared wholesale by the runner.
    st.ret((uint32_t)*(int32_t *)((uint8_t *)t + 0x030));  // localSlot (possibly written)
    st.ret((uint32_t)f.slots[0].dpid);                     // remove wrote slot 0?
    st.ret((uint32_t)f.handlers[0].bHasUpdate);
    st.ret((uint32_t)f.handlers[1].bHasUpdate);
    st.ret((uint32_t)f.handlers[2].bHasUpdate);
}

// CNetTransport_FlushPendingAckBatchesAllPlayers (0x00411d80, thiscall
// ECX=self, bare RET; pack asm 0x00411d80..1f79 THIS session). Round-robin
// over players (bound = table->count [self+0x14]): ackRecords[idx] stride
// 0x43, SIGNED count WORD at +0x325 (0x00411db6 TEST/CMP), payload seq dwords
// at +0x327, send buffer for the multi branch starts at the DWORD BELOW the
// count (+0x324). count 0 skip (0x00411dba); count 1: wire map pinned,
// pkt[5] on the caller stack = { map[3], seq DWORD [rec+0x327] }
// (0x00411dd8..f7) then AppendPacket 0x00411fe0 (coalesce on, buffers[1+idx],
// the idx==-1 arm at 0x00411dfd is DEAD - the loop var starts at 0) or the
// INLINE dpid read under CS (0x00411e3e..5e) + DirectPlaySendRaw(self, dpid,
// pkt, 5, 4); dpid 0 -> bSent = 1 WITHOUT send (0x00411e65). count != 1
// (>1 in our arms): nLen = nAcks*4+3 (MOVSX+LEA 0x00411e97..9f); coalesce
// on -> INLINE append copy (0x00411ed5..f25, same math as 0x00411fe0;
// no-fit -> 0x00411edf EAX=0, the count word SURVIVES for a retry);
// coalesce off -> GetPlayerDPIDSafe 0x00411f80 (fail -> bSent 1, 0x00411f39)
// else SendRaw(rec, nLen). Result != 0 clears the count word
// (0x00411e89 / 0x00411f58). Arms (index % 5, M135j session 511):
// 0 coalesce, 1 coalesce (random counts cover single AND multi),
// 2 direct single/multi (SendRaw hook path armed), 3 direct,
// 4 lazy-init: pre-call NetOpcodeTable_Initialize 0x00407520, free its map
//   and clear g_bNetOpcodeTableInit_573d38, so the tested call takes the
//   CALL block 0x00411dd3 and re-allocs the SAME freed block (M135i
//   recipe); map[3] then comes from the real built table.
// TWO FIXES by session 511 (the gate had sat at 6/33 blocks since it was
// written): (1) the ack record loop stored the +0x324 dword AFTER the
// +0x325 count word - that store zeroes bytes +1..+3 and erased the
// flag, so the ORIGINAL always read count 0 and every loop-body block
// stayed unreached (both sides agreed, hence PASS); the batch layout
// makes this overlap by design (opcode byte +0x324, count word +0x325,
// seq dwords +0x327): stores now run dword, seq, count LAST.
// (2) 0x00411e02 and 0x00411e35 (the idx == -1 arms of the coalesce /
// inline buffer selection) are DEAD here: EBP is the loop index, started
// at 0 by XOR EBP,EBP at 0x00411d87 and only INC'd. wire[3] = 0x20 so the
// single pkt hits entry[1] of the dispatcher table on the SendRaw walker
// path. No timeGetTime: backoff threshold 0x7FFFFFFF and hr != BUSY.
typedef void (__attribute__((thiscall)) *FlushAcks_t)(CNetTransportSt *);
RE_SELFTEST(0x00411d80, "CNetTransport_FlushPendingAckBatchesAllPlayers", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *packed = (uint8_t *)st.buf(1, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);

    int arm = (int)(st.index % 5);
    StSendFixtures f;
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, arm >= 2);

    bool lazyInit = (arm == 4);
    uint32_t mapByte3 = 0;
    if (lazyInit) {
        // Pre-call the ORIGINAL NetOpcodeTable_Initialize (0x00407520), probe
        // the deterministic map byte [map+3] the function reads at 0x00411de2,
        // free the map and clear the flag: the call under test then runs the
        // CALL block 0x00411dd3 and re-allocs the SAME freed block.
        st.ignore(0x0056f920, 0x400);                   // SmartHeap control
        RE_FUNC(void (*)(void), 0x00407520)();
        mapByte3 = (uint32_t)(((uint8_t *)(uintptr_t)g_abyWireOpcodeTable_573d3c)[3]);
        crt_free((void *)(uintptr_t)g_abyWireOpcodeTable_573d3c);
        g_abyWireOpcodeTable_573d3c = NULL;
        g_bNetOpcodeTableInit_573d38 = 0;
        st.ret(mapByte3);
    }

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;
    table->count = (int32_t)st.range(1, 4);
    table->localDpid = 0x1000u + (uint32_t)st.range(0, 2);
    table->localSlot = (int32_t)st.range(0, 4) - 1;
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    t->bCoalesceEnabled = (arm <= 1) ? 1 : 0;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    for (int i = 0; i < 5; i++) {
        SCoalesceSendBuffer *cb =
            (SCoalesceSendBuffer *)((uint8_t *)t + 0x26c + (uintptr_t)i * 0x20);
        cb->pBuffer = backing;
        cb->pBundleHdr = hdrs + i * 8;
        cb->nCapacity = 1024;
        cb->nOffset = (int32_t)st.range(0, 64);
        cb->nRemaining = (int32_t)st.range(0, 24);         // fit AND no-fit both reachable:
                                                           // single needs 7 (0x00411fe0),
                                                           // multi nAcks*4+5 = 13/17 (0x00411edd)
        *(int16_t *)(hdrs + i * 8 + 1) = 0;                // count word: append bumps it
    }

    // ack records — store ORDER matters (session 511 fix): the old code wrote
    // the +0x324 payload DWORD after the +0x325 count word; that dword spans
    // bytes +0..+3 and zeroed the just-written count, so the function read
    // count 0 in EVERY case (6/33 blocks). The batch is laid out as opcode
    // byte +0x324, count word +0x325, seq dwords +0x327 - write the dword
    // first, the count word LAST.
    for (int i = 0; i < table->count; i++) {
        uint8_t *rec = (uint8_t *)t + 0x324 + (uintptr_t)i * 0x43;
        rec[0] = (uint8_t)((arm == 4) ? mapByte3 : 0x20u);  // batch opcode byte
        for (int s = 0; s < 16; s++)
            *(uint32_t *)(rec + 3 + 4 * s) = 0x77000000u + (uint32_t)(i * 16 + s);
        int16_t nAcks = (int16_t)st.range(0, 3);
        *(int16_t *)(rec + 1) = nAcks;                     // +0x325, written LAST
    }

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    g_dpSendHr = (arm <= 1) ? 0u : st_ntPickSendHr(st, false);
    g_dpCapsHr = (arm >= 2) ? (uint32_t)(st.range(0, 1) ? 1u : 0u) : 0u;
    g_dpSendCalls = 0; g_dpCapsCalls = 0;
    *(uint32_t *)((uint8_t *)t + 0x1d0) = 0x7FFFFFFFu;

    st.call<FlushAcks_t>(t);

    st.ret((uint32_t)g_dpSendCalls);                       // 1 per unsent single/multi ack
    st.ret((uint32_t)g_dpCapsCalls);
    st.ret((uint32_t)f.handlers[0].bHasUpdate);
    st.ret((uint32_t)f.handlers[1].bHasUpdate);
    st.ret((uint32_t)f.handlers[2].bHasUpdate);
    for (int i = 0; i < table->count; i++) {
        uint8_t *rec = (uint8_t *)t + 0x324 + (uintptr_t)i * 0x43;
        st.ret((uint32_t)*(int16_t *)(rec + 1));           // cleared iff bSent != 0
    }
}

// CNetTransport_FlushUnreliableSendQueue (0x00410b00, thiscall ECX=self,
// stack {nPriority 1..3}, RET 4; pack asm 0x00410b00..0d99 THIS session).
// The P119k "NOT TESTABLE - needs a live packet heap" verdict is reversed:
// the DP calls mock on g_dpVtbl5260, and the refcount<=0 free path uses the
// same static heap fixture as the 0x004107d0 gate (0x00410860 does not touch
// the pool fields there). Direct-DPID branch = pre-send hooks (0x00410da0,
// gated on [disp+0x10]) + the inline Send/GetPlayerCaps/FindSlot/Resolve/
// Remove ladder at 0x00410b75..e6; slot branch = coalesce append (0x00411fe0
// via 0x00410c84/0x00410c97, buffers[0] for target -1 at 0x00410c7d, else
// 1+target) or CS dpid read + DirectPlaySendRaw (0x00410ce7). pPacketBlock
// NULL -> straight drop (0x00410b2d). Loop advances BEFORE the remove test
// (0x00410cee), so a kept node does not stall the walk; unlink quads
// (0x00410cfc..d47, head/tail re-indexed from the ARG slot at 0x00410d0b),
// DEC word [block+2] + re-read + SIGNED <=0 free (header-4), scalar dtor
// (0x00419cb0 PUSH 0) and the +0x230 pool push (0x00410d82). No timeGetTime:
// backoff threshold 0x7FFFFFFF and hr != BUSY. Arms (index % 5):
//   0 direct nodes, dispatcher NULL, mixed hr
//   1 direct + hook walker armed (payload byte0 opcode) + hr<0 ladder
//   2 coalesce ON, slot targets (fit/no-fit -> remove/keep)
//   3 coalesce OFF, slot targets (dpid 0 / -1 -> drop, else SendRaw)
//   4 mixed chain incl. pPacketBlock NULL and the heap-free arm (node 0
//     refcount 1, heap.pUsedBlocksHead = the static heapNodes[0])
typedef void (__attribute__((thiscall)) *FlushUnrel_t)(CNetTransportSt *, uint32_t);
RE_SELFTEST(0x00410b00, "CNetTransport_FlushUnreliableSendQueue", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    SNetUnreliableQueueNodeSt *nodes =
        (SNetUnreliableQueueNodeSt *)st.buf(1, 3 * sizeof(SNetUnreliableQueueNodeSt));
    memset(nodes, 0, 3 * sizeof(SNetUnreliableQueueNodeSt));
    SNetPacketHeapNodeSt *heapNodes =
        (SNetPacketHeapNodeSt *)st.buf(2, 3 * sizeof(SNetPacketHeapNodeSt));
    memset(heapNodes, 0, 3 * sizeof(SNetPacketHeapNodeSt));
    uint8_t *packed = (uint8_t *)st.buf(3, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *pkt = (uint8_t *)st.buf(4, 3 * 0x18); memset(pkt, 0, 3 * 0x18);
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);

    int arm = (int)(st.index % 5);
    StSendFixtures f;
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, arm == 1);

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;
    table->count = 4;
    table->localDpid = 0x1000u + (uint32_t)st.range(0, 2);
    table->localSlot = (int32_t)st.range(0, 4) - 1;
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    uint32_t prio = st.range(1, 3);
    int chainLen = (int)st.range(0, 3);
    bool freeArm = (arm == 4 && st.range(0, 1) != 0);
    t->packetHeap.pUsedBlocksHead = NULL;
    t->packetHeap.pFreeBlocksHead = NULL;
    if (freeArm) {
        *(void **)(pkt + 0) = &heapNodes[0];
        t->packetHeap.pUsedBlocksHead = &heapNodes[0];
    }
    for (int i = 0; i < chainLen; i++) {
        SNetUnreliableQueueNodeSt *n = &nodes[i];
        n->pPrev = (i > 0) ? &nodes[i - 1] : NULL;
        n->pNext = (i + 1 < chainLen) ? &nodes[i + 1] : NULL;
        n->dwExpireTick = st.rand();                       // never read by 0x00410b00
        bool direct = (arm == 0 || arm == 1) ? true
                      : (arm == 4 && st.range(0, 1) != 0);
        n->bIsDirectDPID = direct ? 1 : 0;
        if (direct)
            n->dwTarget = (st.range(0, 3) == 0) ? 0x77777777u
                                                : 0x1000u + (uint32_t)st.range(0, 2);
        else
            n->dwTarget = (st.range(0, 1) != 0) ? 0xFFFFFFFFu        // -1
                                                : (uint32_t)st.range(0, 3);
        uint8_t *blk = pkt + i * 0x18;
        bool nullPkt = (arm == 4 && st.range(0, 3) == 0);
        n->pPacketBlock = nullPkt ? NULL : (SNetPacketHeaderSt *)(blk + 4);
        if (!nullPkt) {
            *(int16_t *)(blk + 4) = (int16_t)st.range(2, 9);         // nSize
            *(int16_t *)(blk + 6) = (int16_t)((i == 0 && freeArm) ? 1
                                                                  : st.range(2, 5));
            blk[8] = (uint8_t)(st.range(0, 3) == 0 ? 0x55 : 0x10 + 0x10 * (int)st.range(0, 2));
        }
    }
    SNetQueueListSt *q = &t->unreliableQueues[prio - 1];
    q->pHead = (chainLen > 0) ? &nodes[0] : NULL;
    q->pTail = (chainLen > 0) ? &nodes[chainLen - 1] : NULL;
    t->freeListUnreliableNodes.pFreeHead = NULL;

    t->bCoalesceEnabled = (arm == 2) ? 1 : 0;
    for (int i = 0; i < 5; i++) {
        SCoalesceSendBuffer *cb =
            (SCoalesceSendBuffer *)((uint8_t *)t + 0x26c + (uintptr_t)i * 0x20);
        cb->pBuffer = backing;
        cb->pBundleHdr = hdrs + i * 8;
        cb->nCapacity = 1024;
        cb->nOffset = (int32_t)st.range(0, 64);
        cb->nRemaining = (arm == 2) ? (int32_t)st.range(0, 12) : (int32_t)st.range(8, 600);
        *(int16_t *)(hdrs + i * 8 + 1) = 0;
    }

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    g_dpSendHr = st_ntPickSendHr(st, false);
    g_dpCapsHr = (g_dpSendHr & 0x80000000u) ? (uint32_t)st.range(0, 1) : 0u;
    g_dpSendCalls = 0; g_dpCapsCalls = 0;
    *(uint32_t *)((uint8_t *)t + 0x1d0) = 0x7FFFFFFFu;

    st.call<FlushUnrel_t>(t, prio);

    st.ret((uint32_t)g_dpSendCalls);
    st.ret((uint32_t)g_dpCapsCalls);
    st.ret((uint32_t)f.handlers[0].bHasUpdate);
    st.ret((uint32_t)f.handlers[1].bHasUpdate);
    st.ret((uint32_t)f.handlers[2].bHasUpdate);
}

// CNetTransport_FlushReliableRetryQueue (node mirror SNetRetryQueueNodeSt is
// the file's existing one, line ~1553, fields verified against the pack asm of
// 0x00411120 THIS session: +0x00 pNext, +0x04 pPrev, +0x08 bDirect, +0x0c
// target, +0x10 nextRetryTick, +0x14 packetBlock, +0x1c retryCount). (0x00411120, thiscall ECX=self, bare
// RET; pack asm 0x00411120..14b1 THIS session). timeGetTime PINNED (entry
// CALL 0x00411129 + backoff + reschedule). Loop cutoff slot E-0x58 written
// ONCE (0x00411135) - a node with [node+0x10] > now returns (JA 0x004114aa),
// never refreshes. pPkt NULL branch: advance (0x00411159), UnlinkNode
// (0x00401d80, ECX = &head slot 0x0041115d), the DEAD re-test of [node+0x14]
// (0x00411168 - it was NULL), always ReturnNode (0x0041ab00 ECX = &pool
// +0x254). NON-guaranteed ([self+0x220] == 0, 0x004111aa JZ 0x0041135b):
// slot -> CoalesceOrSendUnreliable 0x00411740 (0x00411480), direct -> the
// second inline Send ladder (0x0041135b..1470, flags 1); accepted ->
// reschedule node+0x10 = pinned now + [self+0x22c] (0x00411489..95) and
// +0x1c++; the cutoff is NOT refreshed (a fresh reschedule never re-fires
// in the SAME pass). GUARANTEED: target resolution (slot -1 -> dpid 0 with
// HAS target 0x004111bf/f7; CS read; dpid 0 -> skip send -> unlink/free/
// recycle), inline Send at 0x0041124e; the quirk: hr<0 non-drop ->
// "continue" WITHOUT advancing (0x00411312) = forever loop, so guaranteed
// hr is restricted to >= 0 and the two drop codes. Free path kept off
// (refcount >= 2, the 0x00410a20 walk stays out - same decision as the
// 0x00410940 gate). Arms (index % 4): 0 guaranteed+direct, 1 guaranteed+
// slot(-1/zero dpid skip), 2 non-guar+slot (append fit/no-fit), 3 non-guar+
// direct with future-tick node.
typedef void (__attribute__((thiscall)) *FlushRel_t)(CNetTransportSt *);
RE_SELFTEST(0x00411120, "CNetTransport_FlushReliableRetryQueue", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    SNetRetryQueueNodeSt *nodes =
        (SNetRetryQueueNodeSt *)st.buf(1, 3 * sizeof(SNetRetryQueueNodeSt));
    memset(nodes, 0, 3 * sizeof(SNetRetryQueueNodeSt));
    uint8_t *packed = (uint8_t *)st.buf(3, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *pkt = (uint8_t *)st.buf(4, 3 * 0x18 + 0x10); memset(pkt, 0, 3 * 0x18 + 0x10);
    // the +0x10 tail is the heap-node struct FreeBlockByPayloadPtr 0x00410a20
    // finds via *(pPayload-4) (0x00410a32): pNext/pPrev stay 0, the zeroed
    // packetHeap at t+0x30c takes the "empty free list" arm (0x00410a59/0x00410a6b
    // in the rebuilt twin) and only writes t's list heads.
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);

    int arm = (int)(st.index % 4);
    bool guaranteed = (arm <= 1);
    StSendFixtures f;
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, arm == 1 || arm == 3);

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;
    table->count = 4;
    table->localDpid = 0x1000u + (uint32_t)st.range(0, 2);
    table->localSlot = (int32_t)st.range(0, 4) - 1;
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    *(int32_t *)((uint8_t *)t + 0x220) = guaranteed ? 1 : 0;
    *(int32_t *)((uint8_t *)t + 0x22c) = (int32_t)st.range(1, 1000);   // nRetryInterval
    *(int32_t *)((uint8_t *)t + 0x1d0) = 0;                            // hr >= 0 -> backoff (pinned)
    t->bCoalesceEnabled = (arm == 2) ? 1 : 0;
    for (int i = 0; i < 5; i++) {
        SCoalesceSendBuffer *cb =
            (SCoalesceSendBuffer *)((uint8_t *)t + 0x26c + (uintptr_t)i * 0x20);
        cb->pBuffer = backing;
        cb->pBundleHdr = hdrs + i * 8;
        cb->nCapacity = 1024;
        cb->nOffset = (int32_t)st.range(0, 64);
        cb->nRemaining = (arm == 2) ? (int32_t)st.range(0, 12) : (int32_t)st.range(8, 600);
        *(int16_t *)(hdrs + i * 8 + 1) = 0;
    }

    uint32_t now = ST_NT_FIXED_NOW;
    int chainLen = (int)st.range(0, 3);
    for (int i = 0; i < chainLen; i++) {
        SNetRetryQueueNodeSt *n = &nodes[i];
        n->pPrev = (i > 0) ? &nodes[i - 1] : NULL;
        n->pNext = (i + 1 < chainLen) ? &nodes[i + 1] : NULL;
        bool direct = (arm == 0 || arm == 3) ? true : (arm == 1 && st.range(0, 1) != 0);
        n->bIsDirectDPID = direct ? 1 : 0;
        n->nTarget = direct ? (int32_t)(uint32_t)(0x1000u + (uint32_t)st.range(0, 2))
                            : ((st.range(0, 1) != 0) ? -1 : (int32_t)st.range(0, 3));
        n->dwNextRetryTick = (i + 1 == chainLen && arm == 3 && st.range(0, 1) != 0)
                                 ? st.range(now + 1, now + 10000)
                                 : st.range(0, now);
        uint8_t *blk = pkt + i * 0x18;
        n->pPacketBlock = (st.range(0, 3) == 0) ? NULL : (SNetPacketHeaderSt *)(blk + 4);
        if (n->pPacketBlock) {
            *(uint32_t *)blk = (uint32_t)(uintptr_t)(pkt + 3 * 0x18); // heap-node header
            *(int16_t *)(blk + 4) = (int16_t)st.range(2, 9);
            *(int16_t *)(blk + 6) = (int16_t)st.range(1, 5);          // 1: free runs 0x0041133e
            blk[8] = (uint8_t)(st.range(0, 3) == 0 ? 0x55 : 0x10 + 0x10 * (int)st.range(0, 2));
        }
        n->nRetryCount = (int32_t)st.range(0, 10);
        n->unk_18 = 0;
    }
    *(SNetRetryQueueNodeSt **)((uint8_t *)t + 0x260) = (chainLen > 0) ? &nodes[0] : NULL;
    *(SNetRetryQueueNodeSt **)((uint8_t *)t + 0x264) =
        (chainLen > 0) ? &nodes[chainLen - 1] : NULL;
    t->freeListReliableNodes.pFreeHead = NULL;
    t->freeListReliableNodes.nBlockCount = 0;
    t->freeListReliableNodes.pBlockArray = NULL;
    // (session 511: a `t->reliableRetryQueue.pHead = NULL;` line used to follow
    // the +0x260/+0x264 cast stores above and UNWROTE the chain head (+0x260 IS
    // pHead, 0041112f MOV EBP,[ESI+0x260]) - the body only ever saw an empty
    // queue, 2/62 blocks. Removed.)

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    g_dpSendHr = st_ntPickSendHr(st, !guaranteed);
    if (guaranteed && g_dpSendHr == 0xFFFFFFD4u) g_dpSendHr = 0x80070057u; // no spin (quirk 2)
    g_dpCapsHr = (g_dpSendHr & 0x80000000u) ? (uint32_t)st.range(0, 1) : 0u;
    g_dpSendCalls = 0; g_dpCapsCalls = 0;

    st_ntPinTime();
    st.call<FlushRel_t>(t);
    st_ntRestoreTime();

    st.ret((uint32_t)g_dpSendCalls);
    st.ret((uint32_t)g_dpCapsCalls);
    st.ret((uint32_t)f.handlers[0].bHasUpdate);
    st.ret((uint32_t)f.handlers[1].bHasUpdate);
    st.ret((uint32_t)f.handlers[2].bHasUpdate);
    st.ret((uint32_t)*(uint32_t *)((uint8_t *)t + 0x1d8));            // pinned backoff / 0
    st.ret((uint32_t)(uintptr_t)*(void **)((uint8_t *)t + 0x254));    // reliable pool head
}

// CNetTransport_FlushCoalescedSendBuffers (0x004114c0, thiscall ECX=self,
// stack {nForce}, RET 4; pack asm 0x004114c0..1735 THIS session). bCoalesce-
// Enabled == 0 -> return (0x004114c9). buffers[0] broadcast first (0x004114d5
// ..54d): count word [hdr+1] > 0, due = nForce || nOffset >= nFlushThreshold
// || now >= deadline (JC 0x00411550 skips), DirectPlaySendRaw(self, 0, buf,
// nOffset, 4); return 0 -> ++nPendingFails, reset once it EXCEEDS 0x10;
// return 1 -> the INLINE reset (count 0, nOffset 3, nRemaining cap-3, fails
// 0, deadline now+0x21 - NO 0x00412040 call). Then loop k = 0..3 over
// buffers[k+1] (0x00411556..1728): time RE-READ per iteration (0x00411579,
// pinned = constant), count <= 0 skip, due check, dpid = pSlots[k] under CS
// (0x004115ba..dc; the k == -1 arm at 0x004115ac is dead in this loop),
// dpid 0 -> 0x00412040 Reset (0x00411710) and continue; else pre-send-gate
// hooks (0x00411611) + inline Send (0x0041162d) + GetPlayerCaps + the
// FindSlot/Resolve/Remove ladder (0x00406310/0x00404960/0x00413120) +
// backoff (pinned) + stats; ok (>= 0 or drop codes) -> Reset, else fails++
// past 0x10 -> Reset. localSlot is armed >= 1 so the nLocal == 0 &&
// nSlot >= 0 remove never fires for k >= 1 (k == 0 removes - covered by the
// 0x00411b60 gate). Arms (index % 5): 0 coalesce off; 1 all counts <= 0;
// 2 broadcast-only; 3 loop-only; 4 both + hr<0 fail-count arms.
typedef void (__attribute__((thiscall)) *FlushCoalesced_t)(CNetTransportSt *, int32_t);
RE_SELFTEST(0x004114c0, "CNetTransport_FlushCoalescedSendBuffers", 250)
{
    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *packed = (uint8_t *)st.buf(1, 0x18 + 3 * 0x0c + 3 * 0x10 + 3 * 0x10);
    uint8_t *backing = (uint8_t *)st.buf(5, 1024); st.fill(backing, 1024);
    uint8_t *hdrs = (uint8_t *)st.buf(6, 5 * 8); memset(hdrs, 0, 5 * 8);
    uint8_t *wire = (uint8_t *)st.buf(7, 0x100); memset(wire, 0, 0x100);
    backing[0] = 0x55;                                 // opcode: no handler matches

    int arm = (int)(st.index % 5);
    StSendFixtures f;
    st_ntSendFixturesInit(st, f, packed, wire, backing, hdrs, false); // hooks gated off

    NetPlayerTable *table = (NetPlayerTable *)((uint8_t *)t + 0x04);
    table->slots = f.slots;                            // slots[3].dpid == 0 -> Reset arm
    table->count = 4;
    table->localDpid = 0x1000u + (uint32_t)st.range(1, 2);
    table->localSlot = (int32_t)st.range(1, 3);        // never -1, never 0
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    t->bCoalesceEnabled = (arm == 0) ? 0 : 1;
    uint32_t now = ST_NT_FIXED_NOW;
    for (int i = 0; i < 5; i++) {
        SCoalesceSendBuffer *cb =
            (SCoalesceSendBuffer *)((uint8_t *)t + 0x26c + (uintptr_t)i * 0x20);
        cb->pBuffer = backing;
        cb->pBundleHdr = hdrs + i * 8;
        cb->nCapacity = 1024;
        cb->nOffset = (int32_t)st.range(0, 100);
        cb->nRemaining = (int32_t)st.range(0, 1024);
        cb->nFlushThreshold = (int32_t)st.range(0, 100);
        cb->nPendingFails = (int32_t)st.range(0x0F, 0x11);
        cb->dwDeadlineTick = (st.range(0, 1) != 0) ? st.range(0, now)
                                                   : now + st.range(1, 100);
        int16_t cnt;
        if (arm <= 1)                        cnt = (int16_t)((int32_t)st.range(0, 2) - 2);
        else if (arm == 2)                   cnt = (i == 0) ? (int16_t)st.range(1, 3)
                                                            : (int16_t)((int32_t)st.range(0, 2) - 2);
        else                                 cnt = (i == 0) ? (int16_t)((int32_t)st.range(0, 2) - 2)
                                                            : (int16_t)st.range(1, 3);
        *(int16_t *)(hdrs + i * 8 + 1) = cnt;
    }

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x4c / 4] = (void *)&StTest_DPGetPlayerCaps;
    g_dpVtbl5260[0x68 / 4] = (void *)&StTest_DPSend;
    g_dpObj5260 = g_dpVtbl5260;
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
    *(uint32_t *)((uint8_t *)t + 0x08c) = (uint32_t)(uintptr_t)f.disp;
    g_dpSendHr = st_ntPickSendHr(st, true);
    g_dpCapsHr = (g_dpSendHr & 0x80000000u) ? 1u : 0u;
    g_dpSendCalls = 0; g_dpCapsCalls = 0;
    *(uint32_t *)((uint8_t *)t + 0x1d0) = 0;           // hr >= 0 -> pinned backoff

    st_ntPinTime();
    st.call<FlushCoalesced_t>(t, (int32_t)st.range(0, 1));
    st_ntRestoreTime();

    st.ret((uint32_t)g_dpSendCalls);                   // <= 5 (broadcast + 4 slots)
    st.ret((uint32_t)g_dpCapsCalls);
    st.ret((uint32_t)*(uint32_t *)((uint8_t *)t + 0x1d8));
}

// =========================================================================
// 136c chunk 4 (session 366, LAST chunk of the batch): the 8 remaining blind
// functions of src/game/net_transport.cpp - 0x00411f80, 0x004120c0,
// 0x00412160, 0x00412370, 0x00412960, 0x004129d0, 0x00412a10, 0x00412ad0.
// Seven gates + one RE_SELFTEST_SKIP (0x00412160). Chunk rule: no FRESH
// CRT-heap pointer is ever left in a compared buffer (the 0x0040f450 /
// 0x004141e0 blocker - the two sides' mallocs live at different addresses),
// so every arm that reaches 0x005230f0 either stores nothing (both pool grow
// arms return at 0x004120e8/0x004120fa before any store) or the function
// zeroes the field again itself (0x004129ec for the dtor's slots).
// Q52 VA margin: only rare arms touch the SmartHeap machinery at all, and the
// two gates that do run 40 cases instead of 300.
// =========================================================================

// CNetPlayerTable_GetPlayerDPIDSafe (0x00411f80, thiscall ECX=self, RET 8;
// pack asm 0x00411f80..fd THIS session): idx == -1 -> *pOut = 0 and return 1
// WITHOUT touching the CS (0x00411f88..9e); else Enter CS [self+0x30],
// *pOut = pSlots[idx].dpid (0x00411fac..ba: pSlots + (idx<<5), dpid at slot
// +0x00; NO bounds check - idx is used raw, so the arms stay inside the
// buffer), Leave, and return *pOut != 0 with *pOut RE-READ from memory
// (0x00411fc2 MOV ECX,[ESI] - the rebuilt body re-reads too). CS static-init
// mirror as in the 0x00412a40 gate.
RE_SELFTEST(0x00411f80, "CNetPlayerTable_GetPlayerDPIDSafe", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(NetPlayerTable *, int32_t, uint32_t *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;

    int32_t idx = (st.range(0, 4) == 0) ? -1 : (int32_t)st.range(0, 7);
    if (idx >= 0 && st.range(0, 3) == 0) {
        slots[idx].dpid = 0;                      // the "no player here" arm
    }

    uint32_t *pOut = (uint32_t *)st.buf(2, sizeof(uint32_t));
    st.fill(pOut, sizeof(uint32_t));

    st.ret((uint32_t)st.call<Fn>(table, idx, pOut));
}

// CFreeListPool_Alloc (0x004120c0, thiscall ECX=self, bare RET; asm re-read
// with asm.py THIS session, 0x004120c0..53). Arms (M135j session 511 turned
// the old "grow path is not armable" verdict around):
//  (a) pFreeHead != 0 -> pop at 0x00412146: EAX = head, head = *(head) - the
//      chain nodes are st.buf, so the returned pointer compares equal;
//  (b) head == 0 && nBlockCount == 0 -> 0x004120d2 JZ -> XOR EAX (NULL);
//  (c) head == 0 && nBlockCount = 0x0FFFFFFF -> size 0xFFFFFFF0 (SHL 4 at
//      0x004120d6 overflows into a huge request), malloc fails -> 0x004120e8
//      JZ -> NULL with NO store to the pool (pBlockArray never reached, so no
//      CDynArray fixture is needed);
//  (d) grow SUCCESS (arm == 5): head == 0, nBlockCount 1..3 mallocs
//      nBlockCount*0x10 at 0x004120da, then CDynArray_InsertAt 0x00409c40
//      (thiscall ECX=pool+0x08 array, int index [E+0x4] = -1 -> append,
//      void *pItem EDX = &stack slot, RET 4, returns 1 at 0x00409d0f) stores
//      the block into the array fixture; the loop at 0x0041210e threads the
//      0x10-byte nodes ([node]=node+0x10), 0x0041212e links the LAST node to
//      the old head, and 0x00412133/35 set pFreeHead = *[first node] (the
//      SECOND node, or NULL for count 1) while EAX returns the FIRST
//      (0x0041212c MOV EAX,EDI). Fresh heap block: the SmartHeap control and
//      arena live inside strat.exe's .data, which the harness rewrites before
//      EVERY side, so both sides receive the same block address (M135i
//      recipe, verified 2026-11-22); the body crt_free()s the returned block
//      afterwards so each case leaves the heap as it found it.
RE_SELFTEST(0x004120c0, "CFreeListPool_Alloc", 40)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CFreeListPool *);

    CFreeListPool *pool = (CFreeListPool *)st.buf(0, sizeof(CFreeListPool));
    uint8_t *chain = (uint8_t *)st.buf(1, 3 * 0x10);
    st.fill(pool, sizeof(CFreeListPool));
    st.fill(chain, 3 * 0x10);

    CDynArray *arr = (CDynArray *)st.buf(2, sizeof(CDynArray));   // grow-arm block array
    uint32_t *arrData = (uint32_t *)st.buf(3, 8 * 4);             // its element buffer
    memset(arr, 0, sizeof(CDynArray));
    memset(arrData, 0, 8 * 4);

    int32_t arm = (int32_t)st.range(0, 5);
    pool->pBlockArray = NULL;
    if (arm <= 2) {
        int32_t n = (int32_t)st.range(1, 3);      // 1..3 linked 0x10 nodes
        for (int32_t i = 0; i < n; i++) {
            *(void **)(chain + i * 0x10) =
                (i + 1 < n) ? (void *)(chain + (i + 1) * 0x10) : NULL;
        }
        pool->pFreeHead = chain;
        pool->nBlockCount = (int32_t)st.rand();   // never read when head != 0
    } else if (arm == 3) {
        pool->pFreeHead = NULL;
        pool->nBlockCount = 0;                    // 0x004120d2 JZ -> NULL
    } else if (arm == 4) {
        pool->pFreeHead = NULL;
        pool->nBlockCount = 0x0FFFFFFF;           // 0xFFFFFFF0: malloc fails
    } else {
        // arm == 5: grow success. nCount < nCapacity so InsertAt takes the
        // no-realloc branch (0x00409c72 JNZ 0x00409cca), index -1 appends at
        // nCount (0x00409c5f JL -> ESI = nCount).
        pool->pFreeHead = NULL;
        pool->nBlockCount = (int32_t)st.range(1, 3);
        arr->pData = arrData;
        arr->nCount = (int32_t)st.range(0, 1);
        arr->nElemSize = 4;
        arr->nCapacity = 2;
        pool->pBlockArray = arr;
    }

    // The malloc-fail arm (arm 4) still runs the SmartHeap engine probe, which
    // leaves fresh arena counters in .data (first diff at 0x0056f936 on the
    // NONDET double-run) - the Q52 SmartHeap control block, ignored here.
    st.ignore(0x0056f920, 0x400);

    void *p = st.call<Fn>(pool);
    st.ret((uint32_t)(uintptr_t)p);
    st.ret((uint32_t)(uintptr_t)pool->pFreeHead);
    st.ret((uint32_t)pool->nBlockCount);
    if (arm == 5 && p != NULL)
        crt_free(p);   // grow arm only: hand the malloc'ed block back so the
                       // next side/case finds the heap as it started (arm (a)'s
                       // p is a chain node in st.buf - must never be free()d)
}

// RE_SELFTEST_SKIP(0x00412160): CHashTable_Init (thiscall ECX=self, RET 4) -
// CRT_malloc(nBuckets*4) at 0x00412175 stores a FRESH heap pointer into the
// compared table at +0x04 (0x00412185), the same blocker as the 0x0040f450 /
// 0x004141e0 skips. No arm avoids it: bucketCount = 0 spins forever at
// 0x00412199 (SAR EBX,1 of 0 never sets bit 0 - the loop test at 0x0041219b
// stays zero), and a failing malloc leaves EDI = 0 while 0x0041218b still REP
// STOSDs nBytes > 0 dwords through it (fault by design). asm-checked instead:
// nBuckets(+0x00)=arg, ppBuckets(+0x04)=zeroed malloc, and +0x08 = nBuckets-1
// iff the odd part of the count is 1 (the SAR loop at 0x00412199 strips
// factors of 2; CMP EBX,1 at 0x004121a0), else 0.

// CNetTransport_JoinSession (0x00412370, thiscall ECX=self, RET 0xc; pack asm
// 0x00412370..86 THIS session) is a tail-call: it pushes (longName,
// shortName, 0, self) and jumps into CNetTransport_OpenDirectPlaySession
// 0x0040fcc0 with bIsHost = 0. The gate arms the Open-fail early return of
// that callee: 0x0040fcf1 TEST EAX / 0x0040fcf5 XOR -> 0, before GetCaps and
// before the tail CALL 0x0040fea0 that starts the worker thread (that is why
// 0x0040fcc0 itself is skipped; the join-success path stays unarmable here
// too). Mock: DP object at transport +0x88 (0x0040fcdb) on the chunk-3
// 27-slot g_dpVtbl5260 pool, Open = slot +0x60 (idx 24). The session desc is
// zeroed at +0x30/+0x34 so CNetSessionDesc_Assign 0x00405d60 (0x14-dword copy
// at 0x00405d6a) skips its strdupe paths and allocates nothing.
static uint32_t g_dpOpenHrFC;                     // returned by the Open mock
static uint32_t g_dpOpenFlagsFC;                  // flags the callee received
static uint32_t g_dpOpenCallsFC;
static uint32_t __attribute__((stdcall)) StTest_DPOpenFC(void *pDP, void *pDesc, uint32_t flags)
{
    (void)pDP; (void)pDesc;
    g_dpOpenCallsFC++;
    g_dpOpenFlagsFC = flags;                      // SETNZ(bIsHost)+1 at 0x0040fce7..ea
    return g_dpOpenHrFC;
}
RE_SELFTEST(0x00412370, "CNetTransport_JoinSession", 200)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransport *, const CNetSessionDesc *,
                                                    char *, char *);

    CNetTransport *t = (CNetTransport *)st.buf(0, 0x454);
    st.fill(t, 0x454);
    *(uint32_t *)((uint8_t *)t + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;

    for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
    g_dpVtbl5260[0x60 / 4] = (void *)&StTest_DPOpenFC;
    g_dpObj5260 = g_dpVtbl5260;
    g_dpOpenHrFC = st.range(0, 1) ? 0x88770100u : 0x80000001u;   // always != 0
    g_dpOpenFlagsFC = 0; g_dpOpenCallsFC = 0;

    CNetSessionDesc *desc = (CNetSessionDesc *)st.buf(1, 0x60);
    st.fill(desc, 0x60);
    *(uint32_t *)((uint8_t *)desc + 0x30) = 0;    // no strdupe (0x00405d80 JZ)
    *(uint32_t *)((uint8_t *)desc + 0x34) = 0;

    char *nmShort = (char *)st.buf(2, 0x20);
    char *nmLong = (char *)st.buf(3, 0x20);
    st.fill(nmShort, 0x20); st.fill(nmLong, 0x20);
    nmShort[0x1f] = 0; nmLong[0x1f] = 0;

    st.ret((uint32_t)st.call<Fn>(t, desc, nmShort, nmLong));  // -> 0
    st.ret(g_dpOpenCallsFC);                                   // -> 1
    st.ret(g_dpOpenFlagsFC);                                   // -> 1 (join)
    st.ret((uint32_t)t->bIsHost);                              // 0x0040fe8c not reached
    st.ret((uint32_t)t->nMaxPacketSize);                       // caps not fetched
}

// CNetPlayerTable_Ctor (0x00412960, thiscall ECX=self, RET 0xc; pack asm
// 0x00412960..ca THIS session). InitializeCriticalSection on +0x30 (the CS
// fields stay deterministic: no contention, no OwningThread yet), stores
// pDP -> +0x00, +0x04 = 0, arg3 -> +0x14, +0x28 = 0, +0x2c = -1, +0x08 = 0,
// +0x10 = 0, then CALL 0x00413460(table, 0, arg2, 0), zeroes g_5745b4/b8/bc
// and the four callback fields (+0x18..+0x24), then CALL
// 0x004135c0(table, 0, 0, 0).
// arg2 (nSlotsInit) is PINNED to 0: any other value makes the callee
// 0x00413460 free/malloc and store a fresh heap pointer at table +0x08
// (0x004134b2) - the 0x0040f450 blocker. With 0 the CMP at 0x0041348f
// (+0x10 was just zeroed at 0x00412996) is equal -> the whole realloc is
// skipped, so this gate touches NO heap. 0x004135c0 then walks
// nMaxPlayers = 0 slots and returns (its own gate at 0x004135c0 covers it).
RE_SELFTEST(0x00412960, "CNetPlayerTable_Ctor", 300)
{
    typedef NetPlayerTable *(__attribute__((thiscall)) *Fn)(NetPlayerTable *, void *,
                                                            uint32_t, int32_t);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));

    void *pDP = st.buf(1, 0x40);
    st.fill(pDP, 0x40);
    int32_t nReqMax = (int32_t)st.rand();

    NetPlayerTable *ret = st.call<Fn>(table, pDP, 0, nReqMax);
    st.ret((uint32_t)(uintptr_t)ret);                        // == table
    st.ret((uint32_t)(uintptr_t)table->slots);               // == 0 (no realloc)
    st.ret((uint32_t)table->count);                          // +0x10 == 0
    st.ret((uint32_t)table->maxPlayers);                     // +0x14 == nReqMax
    st.ret((uint32_t)table->localDpid);                      // == 0
    st.ret((uint32_t)table->localSlot);                      // == -1
    st.ret((uint32_t)table->unk_04);                         // pOwner == 0
    st.ret((uint32_t)table->unk_0c);                         // nPlayers == 0
    st.ret((uint32_t)(uintptr_t)table->cb[0]);               // == 0
    st.ret((uint32_t)(uintptr_t)table->cb[3]);               // == 0
    st.ret(g_5745b4);                                        // == 0 (0x004129a0)
    st.ret(g_5745b8);
    st.ret(g_5745bc);
}

// CNetPlayerTable_Dtor (0x004129d0, thiscall ECX=self, bare RET; pack asm
// 0x004129d0..02 THIS session): Enter CS, Mem_Free(slots) via 0x00523220,
// slots = 0 (0x004129ec), nMaxPlayers(+0x10) = 0 (0x004129ef), Leave,
// DeleteCriticalSection. The CS is a REAL one (InitializeCriticalSection in
// the arm) so the Delete is well-formed. slots is NULL in 6/8 arms
// (0x00523224 TEST/JZ short-circuits free(NULL) - no SmartHeap engine
// touch); the rare 7th arm mallocs a real 0x100-byte block so the free path
// runs, and 0x004129ec zeroes slots again before the buffers are compared,
// so the fresh address never shows up in the diff. Never an st.buf pointer
// (the 0x0040f9d0 skip: that would corrupt SmartHeap).
RE_SELFTEST(0x004129d0, "CNetPlayerTable_Dtor", 40)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    InitializeCriticalSection(&table->cs);

    if (st.range(0, 6) == 0) {
        void *blk = crt_malloc(8 * sizeof(NetPlayerSlot));   // SmartHeap block
        table->slots = (NetPlayerSlot *)blk;
        if (blk) memset(blk, 0x5a, 8 * sizeof(NetPlayerSlot));
    } else {
        table->slots = NULL;
    }
    table->count = (int32_t)st.rand();                       // +0x10 -> 0

    // the rare real-block arm runs Mem_Free, which touches the SmartHeap
    // engine state (first NONDET diff at 0x0056f936) - the Q52 control block.
    st.ignore(0x0056f920, 0x400);

    st.call<Fn>(table);
    st.ret((uint32_t)(uintptr_t)table->slots);               // == 0
    st.ret((uint32_t)table->count);                          // == 0
}

// CNetPlayerTable_RegisterCallbacks (0x00412a10, thiscall ECX=self, RET 0x10;
// pack asm 0x00412a10..37 THIS session): the four args go to +0x18 ctx,
// +0x1c join, +0x20 leave, +0x24 session-lost (ECX is never re-loaded - the
// 0x004135c0 call at 0x00412a32 gets the entry ECX), then
// SyncPeerBitmasksAndFireCallbacks(table, 0, 0, 0). All slot dpids are 0, so
// the walk takes the 0x004135f6 JZ for every slot: no mask-table read and NO
// callback is called - the join/leave args may be any pointer.
RE_SELFTEST(0x00412a10, "CNetPlayerTable_RegisterCallbacks", 300)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *, void *, void *, void *, void *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    for (int i = 0; i < 8; i++) slots[i].dpid = 0;
    table->slots = slots;
    table->count = (int32_t)st.range(0, 8);                  // +0x10 walk bound
    table->localSlot = (int32_t)st.range(0, 9) - 1;

    void *cbJoin = (st.range(0, 3) == 0) ? NULL : st.buf(3, 8);   // never called
    st.call<Fn>(table, st.buf(2, 8), cbJoin, st.buf(4, 8), st.buf(5, 8));
    st.ret((uint32_t)(uintptr_t)table->cb[0]);
    st.ret((uint32_t)(uintptr_t)table->cb[1]);
    st.ret((uint32_t)(uintptr_t)table->cb[2]);
    st.ret((uint32_t)(uintptr_t)table->cb[3]);
}

// CNetPlayerTable_SetPlayerName (0x00412ad0, thiscall ECX=self, RET 8; pack
// asm 0x00412ad0..20 THIS session): Enter CS, CRT_strncpy 0x00528220 into
// pSlots[nSlot].name(+0x04) with 0x13 (0x00412af0), force name[0x13] = 0
// (0x00412b06), CALL BroadcastNameAndSyncDPlay 0x00413900 with ECX = table
// (0x00412b0b), Leave, return 1 - NO slot bounds check (idx used raw after
// SHL 5). The old file comment's "needs a live DP session" is REVERSED: with
// the transport's pPacketDispatcher (+0x8c) NULL both send branches of
// 0x00413900 skip their handler lookup (0x0041393f / 0x0041399f) and with
// nSlot != nLocalPlayerSlot the DP SetPlayerName block at 0x00413a06 is not
// entered, so nothing DP or heap happens. g_573d38 is pinned 1 so the lazy
// NetOpcodeTable_Initialize never runs. localSlot != 0 also keeps the host
// branch (0x00413914) off.
RE_SELFTEST(0x00412ad0, "CNetPlayerTable_SetPlayerName", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(NetPlayerTable *, int32_t, const char *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 8;

    void *transport = st.buf(2, 0x454);
    memset(transport, 0, 0x454);              // +0x8c pPacketDispatcher = 0
    table->unk_04 = (uint32_t)(uintptr_t)transport;   // pOwner (0x00413900)

    int32_t nSlot = (int32_t)st.range(0, 7);
    int32_t nLocal = (int32_t)st.range(1, 8);         // != 0: client branch
    if (nLocal == nSlot) nLocal = 8;                 // != nSlot: no DP call
    table->localSlot = nLocal;

    g_bNetOpcodeTableInit_573d38 = 1;                // no lazy table build
    uint8_t *wireMap = (uint8_t *)st.buf(4, 0x20);
    st.fill(wireMap, 0x20);
    g_abyWireOpcodeTable_573d3c = wireMap;           // 0x00413997 loads map[6]
                                                     // BEFORE the dispatcher
                                                     // test at 0x004139a6 (the
                                                     // rebuilt C's order - the
                                                     // byte is unused when the
                                                     // handler lookup is skipped)

    char *pSrc = (char *)st.buf(3, 0x20);
    st.fill(pSrc, 0x20);
    pSrc[0x1f] = 0;
    if (st.range(0, 1) == 0) pSrc[st.range(0, 0x1e)] = 0;   // early NUL arm

    st.ret((uint32_t)st.call<Fn>(table, nSlot, pSrc));      // == 1
    st.ret((uint32_t)slots[nSlot].name[0x13]);              // forced 0 (0x00412b06)
    st.ret(slots[nSlot].dpid);                              // untouched
}

// ===========================================================================
// 136d (session 367): batch-2 blind audit of net_transport.cpp (25 hooks).
// Heap-touching gates: SmartHeap is live on BOTH sides (DllMain runs
// crt_compat_set_lib_live(1), so the rebuilt bodies' crt_malloc/crt_free call
// the same 0x005230f0/0x00523220 thunks the original calls). Test bodies obtain
// real blocks by calling the thunk 0x005230f0 directly - it is NOT a hook, so
// both sides run identical 1998 code - and compare only DERIVED values (never
// a fresh pointer). `st.ignore(0x0056f920, 0x400)` covers SmartHeap's control/
// stats block (Q52 recipe). Q52 DIET (mechanism spelled out at
// st_net_sync.cpp:1749 - the harness resets the SmartHeap control block
// before EVERY side of EVERY case, and the next allocation on that side
// re-creates the 0x40000 arena (~256 KiB VA leaked per heap case-SIDE);
// the 32-bit process then nears its VA cliff late in the full suite and
// the st_stats/st_sprite canaries fault on a failing operator new):
// the heap-gating 136d cases run 20-40 (about 350 heap sides added), and
// the 0x00519120/0x005194d0/0x00519560 canaries were dieted 150->60 in
// st_stats.cpp to pay for it (the a70641a4 recipe). The NON-heap 136d
// gates run 120-200 cases; every arm (index % <= 8) is still sampled
// 15+ times.
// ===========================================================================

#define ST_NT_MALLOC ((void *(*)(uint32_t))(uintptr_t)0x005230f0) // crt_malloc label (cdecl by default on i386), decomp/crt_calls.md

// 0x0040f900 CDynArray_Create (fastcall ECX=nElemSize, EDX=nCapacity, stack
// {nGrowBy, bZeroInit}, RET 8; asm 0040f900..8a THIS session): malloc 0x18
// header at 0040f90f -> NULL arm 0040f91b; malloc cap*elem at 0040f92b ->
// free(header) + NULL arm 0040f93b; stores +0x08 elem (0040f956), +0x04 count
// = 0 (0040f95f), +0x0c cap (0040f966), +0x10 E+0x4 (0040f969), +0x14 E+0x8
// (0040f96c); bZeroInit != 0 zeroes the data with REP STOSD + REP STOSB tail
// (0040f971..81). Fresh addresses are never compared; the fields, the
// NULL-ness of both allocations (small sizes -> succeeds both sides) and the
// zero-fill are. cap >= 1 keeps malloc(0) out (allocator-edge risk); the
// ~0x18+cap*elem byte leak per case (nothing frees here); 20 cases per the
// Q52 arena-slot diet above.
RE_SELFTEST(0x0040f900, "CDynArray_Create", 20)
{
    typedef CDynArrayMi *(__attribute__((fastcall)) *Fn)(int32_t, int32_t, int32_t, int32_t);
    st.ignore(0x0056f920, 0x400);

    int32_t elem = (int32_t)st.range(1, 8);
    int32_t cap  = (int32_t)st.range(1, 8);
    int32_t grow = (int32_t)st.rand();
    int32_t zero = (int32_t)(st.index & 1);

    CDynArrayMi *a = st.call<Fn>(elem, cap, grow, zero);
    st.ret((uint32_t)(a != NULL));
    if (a != NULL) {
        st.ret((uint32_t)(a->nCount == 0));
        st.ret((uint32_t)(a->nElemSize == elem));
        st.ret((uint32_t)(a->nCapacity == cap));
        st.ret((uint32_t)(a->nGrowBy == grow));
        st.ret((uint32_t)(a->bZeroInit == zero));
        st.ret((uint32_t)(a->pData != NULL));
        uint32_t n = (uint32_t)elem * (uint32_t)cap, allz = 1;
        const uint8_t *d = (const uint8_t *)a->pData;
        for (uint32_t i = 0; i < n; i++) allz &= (d[i] == 0) ? 1u : 0u;
        st.ret(zero != 0 ? allz : 1u);
    }
}

// 0x0040fbd0 CDynArray_Destroy (thiscall ECX=self, bare RET; asm 0040fbd0..f0
// THIS session): self NULL -> done (0040fbd5); pData != 0 -> free(data) at
// 0040fbde; then free(self) at 0040fbe7 UNCONDITIONALLY once self != NULL
// (0040fbe6 not guarded by the pData test). So the only heap-free arms use
// REAL blocks: the body malloc's self (0x18) and optionally its pData with
// the exe's own SmartHeap thunk, which the function under test then frees
// through its own 0x00523220 arm - original and rebuilt free the SAME heap.
// Outputs (freed blocks) are not readable afterwards, so the differential is
// faults + the ignored-window carve-out + "no writes outside it"; the malloc
// success flags are compared so a divergent allocation is still visible.
RE_SELFTEST(0x0040fbd0, "CDynArray_Destroy", 20)
{
    typedef void (__attribute__((thiscall)) *Fn)(CDynArrayMi *);
    st.ignore(0x0056f920, 0x400);

    int32_t arm = (int32_t)(st.index % 3);
    st.ret((uint32_t)arm);
    if (arm == 0) {
        st.call<Fn>((CDynArrayMi *)NULL);
        return;
    }

    CDynArrayMi *self = (CDynArrayMi *)ST_NT_MALLOC(0x18);
    st.ret((uint32_t)(self != NULL));
    if (self == NULL) { st.call<Fn>((CDynArrayMi *)NULL); return; }  // allocator edge: keep both sides alike
    self->pData     = (arm == 1) ? ST_NT_MALLOC((uint32_t)st.range(1, 64)) : NULL;
    self->nCount    = (int32_t)st.rand();
    self->nElemSize = (int32_t)st.range(1, 8);
    self->nCapacity = (int32_t)st.range(1, 8);
    self->nGrowBy   = (int32_t)st.rand();
    self->bZeroInit = (int32_t)st.rand();
    if (arm == 1) st.ret((uint32_t)(self->pData != NULL));
    st.call<Fn>(self);                                   // frees pData (arm 1) then self
}

// 0x004162b0 CDynArray_FreeAndNullPtr (stdcall stack {CDynArray **holder},
// RET 4; asm 004162b0..dc THIS session): pArr = *holder (004162b6); pArr != 0
// -> free(pData) at 004162c3 (guarded by 004162c0) + free(pArr) at 004162cc;
// ALWAYS stores *holder = 0 (004162d4, after LAB_004162d4 is reached from both
// arms). ECX is unused (the d3dapp.cpp:438 "thiscall" label is wrong: the arg
// is at E+0x4 and the RET is 4). holder lives in a compared st.buf, so the
// clear is directly differential; the frees use real SmartHeap blocks exactly
// as in the 0x0040fbd0 gate above.
RE_SELFTEST(0x004162b0, "CDynArray_FreeAndNullPtr", 20)
{
    typedef void (__stdcall *Fn)(CDynArrayMi **);
    st.ignore(0x0056f920, 0x400);

    CDynArrayMi **holder = (CDynArrayMi **)st.buf(0, sizeof(CDynArrayMi *));
    st.fill(holder, sizeof(CDynArrayMi *));

    int32_t arm = (int32_t)(st.index % 3);
    st.ret((uint32_t)arm);
    *holder = NULL;                                       // the real NULL arm (004162ba)
    if (arm != 0) {
        CDynArrayMi *self = (CDynArrayMi *)ST_NT_MALLOC(0x18);
        st.ret((uint32_t)(self != NULL));
        if (self != NULL) {
            self->pData = (arm == 1) ? ST_NT_MALLOC((uint32_t)st.range(1, 64)) : NULL;
            self->nCount = (int32_t)st.rand();
            if (arm == 1) st.ret((uint32_t)(self->pData != NULL));
        }
        *holder = self;
    }

    st.call<Fn>(holder);
    st.ret((uint32_t)(*holder == NULL));                 // 004162d4 store on every arm
}

// 0x00412b30 CNetPlayerTable_SetPlayerSlotField (thiscall(table, nSlot,
// nField, dwValue), RET 0xc; asm 00412b30..00412c72 THIS session):
// slot < 0 (00412b3c) or slot >= [ESI+0x10] (00412b45) -> 0; CS enter at
// 00412b55 ([0x0060058c], arg = table+0x30); store slots + 0x18 + nField*4 +
// slot*0x20 = dwValue (00412b65, LEA ECX = nField + slot*8 then *4 -> stride
// 0x20); then the sync ladder:
//   [ESI+0x2c] == 0 (localSlot unset): [ESI+0x0c] (nPlayers) <= 1 -> leave CS
//     once (00412c59), return 1. Else lazy NetOpcodeTable_Initialize 0x00407520
//     iff [0x00573d38] == 0, read wireMap[7] ([0x00573d3c]+7) BEFORE the
//     dispatcher test [transport+0x8c] (00412b94..9c, the session-366 trap),
//     0x00412c80 FindHandlerObjectByOpcode; handler NULL -> 00412c59 (1).
//   [ESI+0x2c] != 0: wireMap[5] read (00412bef), dispatcher [EBP+0x0c] == 0 ->
//     skip RebuildAndSort 0x00410660, 0x00410fb0 BinarySearch (count 0 -> NULL)
//     -> 00412c59 (1).
// The found-handler arms (CALL 0x0040d270 / 0x0040d3a0, 4 pushes, no RET addr
// checked) are NOT driven - documented uncovered. CS: static-init idiom; only
// the one-enter/one-leave paths run.
RE_SELFTEST(0x00412b30, "CNetPlayerTable_SetPlayerSlotField", 150)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(NetPlayerTable *, int32_t, int32_t, uint32_t);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 8;                                     // +0x10

    void *transport = st.buf(2, 0x454);
    memset(transport, 0, 0x454);                          // +0x8c dispatcher NULL
    table->unk_04 = (uint32_t)(uintptr_t)transport;

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(3, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));      // bNeedsRebuild 0, count 0

    g_bNetOpcodeTableInit_573d38 = 1;                     // no lazy table build
    uint8_t *wireMap = (uint8_t *)st.buf(4, 0x20);
    st.fill(wireMap, 0x20);
    g_abyWireOpcodeTable_573d3c = wireMap;                // map[7]/map[5] reads

    int32_t nField = (int32_t)st.range(0, 1);
    uint32_t value = st.rand();
    int32_t slot;
    int32_t arm = (int32_t)(st.index % 5);
    switch (arm) {
    case 0:                                              // out of bounds -> 0
        slot = (st.range(0, 1) == 0) ? -(int32_t)st.range(1, 4)
                                     : (int32_t)st.range(8, 11);
        break;
    case 1:                                              // localSlot 0, nPlayers <= 1
        table->localSlot = 0;
        table->unk_0c = st.range(0, 1);
        slot = (int32_t)st.range(0, 7);
        break;
    case 2:                                              // localSlot 0, nPlayers > 1, dispatcher NULL
        table->localSlot = 0;
        table->unk_0c = st.range(2, 8);
        slot = (int32_t)st.range(0, 7);
        break;
    case 3:                                              // localSlot != 0, dispatcher NULL
        table->localSlot = (int32_t)st.range(1, 7);
        table->unk_0c = st.range(0, 8);
        slot = (int32_t)st.range(0, 7);
        break;
    default:                                             // localSlot != 0, zeroed dispatcher
        table->localSlot = (int32_t)st.range(1, 7);
        table->unk_0c = st.range(0, 8);
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        slot = (int32_t)st.range(0, 7);
        break;
    }

    int32_t r = st.call<Fn>(table, slot, nField, value);
    st.ret((uint32_t)r);
    st.ret((uint32_t)arm);
    if (slot >= 0 && slot < 8) {
        st.ret(*(uint32_t *)&slots[slot].unk_18[4 * nField]);        // the stored value
        st.ret(*(uint32_t *)&slots[slot].unk_18[4 * (1 - nField)]);  // the other pair word
    }
}

// 0x00412da0 CNetPlayerTable_SetPlayerSlotBothFields (thiscall(table, nSlot,
// pPair), RET 8; asm 00412da0..0x00412f34 THIS session): same bounds checks
// (JL 00412f2d / JGE 00412f2d -> 0); CS enter 00412dc4; 2-dword store loop
// 0x00412dd9..e8 writes pPair[0], pPair[1] to slots + 0x18/0x1c + slot*0x20;
// then the same ladder as 0x00412b30 ([ESI+0x2c] zero -> nPlayers gate with
// wireMap[7], dispatcher +0x8c, 0x00412c80; non-zero -> wireMap[5],
// [disp+0x0c] rebuild gate, 0x00410fb0), with 0x00410fb0/0x00412c80 misses
// landing at 0x00412f15 (one leave, return 1). Found-handler arms (CALL
// 0x0040d3a0 with the DOUBLE-leave pattern at 0x00412e6d/efb) not driven.
RE_SELFTEST(0x00412da0, "CNetPlayerTable_SetPlayerSlotBothFields", 150)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(NetPlayerTable *, int32_t, const uint32_t *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 8;

    void *transport = st.buf(2, 0x454);
    memset(transport, 0, 0x454);
    table->unk_04 = (uint32_t)(uintptr_t)transport;

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(3, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));

    g_bNetOpcodeTableInit_573d38 = 1;
    uint8_t *wireMap = (uint8_t *)st.buf(4, 0x20);
    st.fill(wireMap, 0x20);
    g_abyWireOpcodeTable_573d3c = wireMap;

    uint32_t *pair = (uint32_t *)st.buf(5, 8);
    st.fill(pair, 8);

    int32_t slot;
    int32_t arm = (int32_t)(st.index % 5);
    switch (arm) {
    case 0:
        slot = (st.range(0, 1) == 0) ? -(int32_t)st.range(1, 4)
                                     : (int32_t)st.range(8, 11);
        break;
    case 1:
        table->localSlot = 0;
        table->unk_0c = st.range(0, 1);
        slot = (int32_t)st.range(0, 7);
        break;
    case 2:
        table->localSlot = 0;
        table->unk_0c = st.range(2, 8);
        slot = (int32_t)st.range(0, 7);
        break;
    case 3:
        table->localSlot = (int32_t)st.range(1, 7);
        table->unk_0c = st.range(0, 8);
        slot = (int32_t)st.range(0, 7);
        break;
    default:
        table->localSlot = (int32_t)st.range(1, 7);
        table->unk_0c = st.range(0, 8);
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        slot = (int32_t)st.range(0, 7);
        break;
    }

    int32_t r = st.call<Fn>(table, slot, pair);
    st.ret((uint32_t)r);
    st.ret((uint32_t)arm);
    if (slot >= 0 && slot < 8) {
        st.ret(*(uint32_t *)&slots[slot].unk_18[0]);      // pPair[0]
        st.ret(*(uint32_t *)&slots[slot].unk_18[4]);      // pPair[1]
    }
}

// 0x00416850 CDirectPlayLobby_SortEnumeratedSessionsAndPlayers (stdcall
// (holder {CDynArray* sessions}, sortPlayers), RET 8; asm 00416850..0x004168ff
// THIS session): holder NULL -> return (00416859); qsort(arr->pData,
// arr->nCount, 4, cmp 0x00417040) at 0041687f (count taken via TEST/JZ-guard
// at 0041685f..6c; base via 00416870..74); if sortPlayers != 0 (0041688d) the
// session loop 004168a2..f0 runs nCount times taking element i via
// data[nElemSize*(nCount-1-i)] (004168b2..bc - REVERSE walk; the i >= nCount
// branch at 004168f8 is unreachable because ESI starts at 0) and if
// element != NULL (004168c2) and element[+0x50] player array != NULL and its
// count != 0, qsort(players->pData, players->nCount, 0x50, cmp 0x004170b0).
// Comparators (rebuilt by name, NOT hooked, in net_transport.cpp:6338/6356):
// sessions compare 16 key bytes at rec+0x08 unsigned; players compare the
// SLOT's first dword (record pointer) - different -> sign(r2-r1), equal ->
// byte-pair string compare at slot+0x08 (terminates on p[0]==q[0]==0 only).
// All keys are generated UNIQUE (no comparator ties) so the sorted array is
// total-ordered and the qsort permutation cannot depend on the algorithm.
// Record-pointer arms use st.buf addresses (same on both sides).
RE_SELFTEST(0x00416850, "CDirectPlayLobby_SortEnumeratedSessionsAndPlayers", 200)
{
    typedef void (__stdcall *Fn)(void **, int32_t);

    void **holder = (void **)st.buf(0, sizeof(void *));       // 8: slot 0 only used
    st.fill(holder, sizeof(void *));
    CDynArraySt *sessArr = (CDynArraySt *)st.buf(1, sizeof(CDynArraySt));
    st.fill(sessArr, sizeof(CDynArraySt));
    uint32_t *sessPtrs = (uint32_t *)st.buf(2, 4 * sizeof(uint32_t));
    st.fill(sessPtrs, 4 * sizeof(uint32_t));
    uint8_t *sessRecs = (uint8_t *)st.buf(3, 4 * 0x54);       // DPSessionRec stride 0x54
    st.fill(sessRecs, 4 * 0x54);
    CDynArraySt *plArr = (CDynArraySt *)st.buf(4, 4 * sizeof(CDynArraySt));
    st.fill(plArr, 4 * sizeof(CDynArraySt));
    uint8_t *plSlots = (uint8_t *)st.buf(5, 4 * 3 * 0x50);    // qsort stride 0x50
    st.fill(plSlots, 4 * 3 * 0x50);
    uint8_t *fakeRecs = (uint8_t *)st.buf(6, 4 * 8);          // targets of player slot ptrs
    st.fill(fakeRecs, 4 * 8);

    int32_t arm = (int32_t)(st.index % 8);
    st.ret((uint32_t)arm);

    if (arm == 0) {                                          // holder NULL
        st.call<Fn>((void **)NULL, (int32_t)st.rand());
        return;
    }
    *holder = (arm == 1) ? NULL : (void *)sessArr;
    if (arm == 1) {                                          // sessions CDynArray NULL
        st.call<Fn>(holder, (int32_t)st.range(0, 1));
        return;
    }

    int32_t nSess = (arm == 2) ? 0 : (int32_t)st.range(1, 4);
    sessArr->pData     = sessPtrs;
    sessArr->nCount    = nSess;
    sessArr->nElemSize = 4;                                  // read at 004168b6
    for (int i = 0; i < 4; i++) {
        uint8_t *rec = sessRecs + (size_t)i * 0x54;
        sessPtrs[i] = (uint32_t)(uintptr_t)rec;
        rec[0x08] = (uint8_t)(0x10 + i * 0x21);              // UNIQUE first key byte
        *(uint32_t *)(rec + 0x50) =
            (arm == 4 || (arm == 7 && (i & 1) == 0)) ? 0u
                                                     : (uint32_t)(uintptr_t)&plArr[i];
    }
    int32_t sortPlayers = (arm == 3) ? 0 : (int32_t)st.range(0, 1);

    for (int i = 0; i < nSess; i++) {
        CDynArraySt *pa = &plArr[i];
        pa->pData  = plSlots + (size_t)i * 3 * 0x50;
        pa->nCount = (arm == 5) ? (int32_t)st.range(0, 3) : (int32_t)st.range(1, 3);
        for (int j = 0; j < pa->nCount; j++) {
            uint8_t *slot = (uint8_t *)pa->pData + (size_t)j * 0x50;
            if (arm == 6) {
                // same-record arm: all slots of this session point at ONE fake
                // record; the byte-pair string at slot+0x08 orders them. Two
                // spellings: first char differs, or first char equal and second
                // differs (exercises the two-bytes-per-iteration loop).
                *(uint32_t *)slot = (uint32_t)(uintptr_t)(fakeRecs + (size_t)i * 8);
                if (st.range(0, 1) == 0) {
                    slot[0x08] = (uint8_t)('a' + j);
                    slot[0x09] = 0;
                } else {
                    slot[0x08] = 'X';
                    slot[0x09] = (uint8_t)('a' + j);
                    slot[0x0a] = 0;
                }
            } else {
                // distinct record pointers -> comparator returns sign(r2-r1),
                // addresses identical on both sides (st.buf).
                *(uint32_t *)slot = (uint32_t)(uintptr_t)(fakeRecs + (size_t)j * 8);
            }
        }
    }

    st.call<Fn>(holder, sortPlayers);
    // the sorted session pointer array and every player slot order are in
    // compared st.buf buffers; nothing else to ret.
}

// 0x00415720 CHashTable_Iterator_Create (thiscall ECX=table UNUSED, bare RET
// 0x0041573b; asm 00415720..3b THIS session): PUSH 8 / CALL crt malloc
// 0x005230f0 / ADD ESP,4 / TEST EAX; non-NULL -> [EAX] = -1 (bucket index),
// [EAX+4] = 0 (node), return the malloc pointer in EAX. The old "CRT_malloc
// heap" NOT-TESTABLE verdict (s.369, quoted at the 0x00415780 fixture note)
// is REVERSED by 136d exactly like 0x0040f900: the fresh address itself is
// never compared, only its NULL-ness and the two init stores read through it.
// 8 bytes/case/side leak (nothing frees the iterator here - caller 0x00414bf0
// owns that), deep inside the Q52 margin. The malloc-fail JZ arm is not
// reachable differentially without exhausting the arena (Q52 - never do that).
RE_SELFTEST(0x00415720, "CHashTable_Iterator_Create", 20)
{
    typedef CHashIterMi *(__attribute__((thiscall)) *Fn)(CHashTableMi *);
    st.ignore(0x0056f920, 0x400);

    CHashTableMi *tbl = (CHashTableMi *)st.buf(0, sizeof(CHashTableMi));
    st.fill(tbl, sizeof(CHashTableMi));

    CHashIterMi *it = st.call<Fn>(tbl);
    st.ret((uint32_t)(it != NULL));
    if (it != NULL) {
        st.ret((uint32_t)it->nBucketIndex);               // -1 (0041572e)
        st.ret((uint32_t)(it->pCurrentNode == NULL));     // 0  (00415734)
    }
}

// RE_SELFTEST_SKIP(0x004141e0): CNetTransport_InitSendBuffersAndRateLimits
// (thiscall, RET; asm 004141e0..43b8 THIS session) - the 5-iteration coalesce
// buffer loop at 0041424c..2e0 is unconditional and stores FIVE fresh malloc
// pointers into the transport buffer itself ([ESI-0x4] at 00414279 and
// [ESI] at 00414280, ESI = transport+0x270 stride 0x20) plus the packet
// header bytes at 0041429e..ac. Fresh heap addresses differ between the two
// sides (the session-366 blocker; the chunk-4 0x00412160 skip names the same
// wall), and unlike the 0x0040f900/0x00415720 reversal there is no derived
// escape: the pointers are written INTO the compared object, not returned to
// the body. Also timeGetTime [0x006007b0] stamps +0x18/+0x288-style tick
// fields per iteration (0041426d EBX+0x21 at 004142c3) and the __ftol float
// rate computation reads the constant at 0x0053b644. No arm avoids any of
// this; every field write happens in transport .data-relative slots.
// asm-checked (this dump) instead of self-tested.

// 0x00414bf0 CNetTransport_ServiceSendQueuesAndTimeouts (thiscall ECX=self,
// bare RET 0x00414de5; asm 00414bf0..0x00414de5 THIS session):
// timeGetTime [0x006007b0] x2 sweeps of the unreliable queues +0x24c/+0x244/
// +0x23c (node +0x10 expireTick <= now -> CALL 0x004107d0, loop until head
// unexpired/NULL); then ESI = a 4th timeGetTime, and iff now >= [EDI+0x450]
// (JC 0x00414d0a else) the seq-id hash at EDI+0x440 ({nBuckets,ppBuckets,mask}
// at +0x440/+0x444/+0x448) is walked with 0x00415720 (8-byte SmartHeap
// iterator, freed at 00414cea through 0x00523220 - FRAME-LOCAL, the fresh
// pointer never lands in a compared buffer) + 0x00415740, keeping the LAST
// node with key <= now (00414caa..b1 JC skips future keys), removing it with
// 0x004156b0 and recycling it via 0x0041ab00 onto the pool head +0x434;
// finally [EDI+0x450] = [EDI+0x44c] + now. Then CALL 0x004101f0
// UpdateRollingAverage(self+0x148, now, 0x14); iff [EDI+0x19c] <= [EDI+0x1d4]
// (JA 00414d28 -> dde) and 5th timeGetTime >= [EDI+0x1d8] (JC -> dde):
// +0x1d8 = 0, loop 0x00414df0(i) i < [EDI+0x14] (0 players -> skip), CALL
// 0x00411120, then the +0x24c walk 0x00414d5f..dc1: [ESI+0x14] NULL -> EAX=1
// (00414d70) else per bIsDirectDPID +0x08 CALL 0x00411b60 / 0x00411740;
// EAX != 0 -> 0x004107d0 removes the node; then 0x00410b00(2), 0x00410b00(1),
// 0x004114c0(0) (the last gated on bCoalesceEnabled +0x268).
// ALL callees are self-tested gates; this gate composes them with a zeroed
// transport + st_ntPinTime (fixed now = ST_NT_FIXED_NOW). The iterator malloc
// is symmetric SmartHeap traffic (st.ignore the control block; 150 cases for
// the Q52 margin, the 0x00410290 precedent).
// Guards for the tail arms that reach FlushReliableRetryQueue 0x00411120:
// static-init player-table CS mirror + lazy NetOpcodeTable pin.
static void st_ntSendTailGuards(re_st_ctx &st, uint8_t *T)
{
    NetPlayerTable *table = (NetPlayerTable *)(T + 0x04);
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;
    g_bNetOpcodeTableInit_573d38 = 1;
    uint8_t *wire = (uint8_t *)st.buf(6, 0x100);
    memset(wire, 0, 0x100);
    g_abyWireOpcodeTable_573d3c = wire;
}

RE_SELFTEST(0x00414bf0, "CNetTransport_ServiceSendQueuesAndTimeouts", 40)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetTransportSt *);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));              // every field starts 0
    uint8_t *T = (uint8_t *)t;

    SNetUnreliableQueueNodeSt *nodes =
        (SNetUnreliableQueueNodeSt *)st.buf(1, 3 * sizeof(SNetUnreliableQueueNodeSt));
    memset(nodes, 0, 3 * sizeof(SNetUnreliableQueueNodeSt));
    uint8_t *blk = (uint8_t *)st.buf(2, 8);             // packet blocks (header 4B)
    memset(blk, 0, 8);
    CHashNodeMi *hn = (CHashNodeMi *)st.buf(3, 3 * sizeof(CHashNodeMi));
    memset(hn, 0, 3 * sizeof(CHashNodeMi));
    CHashNodeMi **buckets = (CHashNodeMi **)st.buf(4, 4 * sizeof(CHashNodeMi *));
    memset(buckets, 0, 4 * sizeof(CHashNodeMi *));

    uint32_t now = ST_NT_FIXED_NOW;
    int32_t arm = (int32_t)(st.index % 6);
    st.ret((uint32_t)arm);

    switch (arm) {
    case 1:                                             // hash walk skipped
        *(uint32_t *)(T + 0x450) = now + 1;
        *(uint32_t *)(T + 0x19c) = 1;                   // +0x19c > +0x1d4 -> tail skipped
        break;
    case 2: {                                           // queue sweeps only
        *(uint32_t *)(T + 0x450) = now + 1;             // skip hash walk
        *(uint32_t *)(T + 0x19c) = 1;                   // skip tail
        *(int16_t *)(blk + 6) = (int16_t)st.range(2, 9);        // refcount >= 2 (header at blk+4)
        nodes[0].pPrev = NULL;
        nodes[0].pNext = &nodes[1];
        nodes[0].dwExpireTick = st.range(0, now);       // expired -> removed
        nodes[0].pPacketBlock = (SNetPacketHeaderSt *)(blk + 4); // +0x14
        nodes[1].pPrev = &nodes[0];
        nodes[1].pNext = NULL;
        nodes[1].dwExpireTick = now + 1;                // unexpired -> loop stops
        t->unreliableQueues[0].pHead = &nodes[0];
        t->unreliableQueues[0].pTail = &nodes[1];
        t->unreliableQueues[1].pHead = &nodes[2];       // one expired node
        t->unreliableQueues[1].pTail = &nodes[2];
        nodes[2].pPrev = nodes[2].pNext = NULL;
        nodes[2].dwExpireTick = 0;
        nodes[2].pPacketBlock = NULL;
        break;
    }
    case 3: {                                           // seq-id hash chain walk
        *(uint32_t *)(T + 0x19c) = 1;                   // skip tail
        *(uint32_t *)(T + 0x440) = 4;                   // nBuckets
        *(void **)(T + 0x444) = buckets;
        *(uint32_t *)(T + 0x448) = 3;                   // mask
        hn[0].key = 5;             hn[0].value = st.rand(); hn[0].pNext = &hn[1];
        hn[1].key = now + 7;       hn[1].value = st.rand(); hn[1].pNext = NULL;
        hn[2].key = 11;            hn[2].value = st.rand(); hn[2].pNext = NULL;
        buckets[1] = &hn[0];                            // chain: 5 (<=now), future
        buckets[3] = &hn[2];                            // chosen: key 11 & 3 = 3
        *(uint32_t *)(T + 0x44c) = 50;                  // purge interval
        break;
    }
    case 4:                                             // tail runs, all empty
        *(uint32_t *)(T + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
        for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
        *(uint32_t *)(T + 0x1d8) = 0;                   // now >= 0 -> block runs
        *(uint32_t *)(T + 0x220) = 1;                   // guaranteed-send flag
        st_ntSendTailGuards(st, T);
        break;
    case 5: {                                           // tail +0x24c NULL-packet node
        *(uint32_t *)(T + 0x088) = (uint32_t)(uintptr_t)&g_dpObj5260;
        for (int i = 0; i < 27; i++) g_dpVtbl5260[i] = (void *)&StTest_DPUnused;
        *(uint32_t *)(T + 0x450) = now + 1;             // skip hash walk
        nodes[0].pPrev = nodes[0].pNext = NULL;
        nodes[0].dwExpireTick = now + 10;               // sweeps leave it
        nodes[0].pPacketBlock = NULL;                   // -> EAX=1 at 00414d70
        t->unreliableQueues[2].pHead = &nodes[0];
        t->unreliableQueues[2].pTail = &nodes[0];
        st_ntSendTailGuards(st, T);
        break;
    }
    default: break;                                     // arm 0: all-zero quick path
    }

    st.ignore(0x0056f920, 0x400);
    st_ntPinTime();
    st.call<Fn>(t);
    st_ntRestoreTime();

    st.ret(now != *(uint32_t *)(T + 0x450));            // arm 1 keeps now+1; others = now(+0x44c)
    st.ret(*(uint32_t *)(T + 0x450));
    st.ret((uint32_t)*(int32_t *)(T + 0x1d8));          // 0 after the tail, else unchanged
    st.ret((uint32_t)(uintptr_t)t->unreliableQueues[0].pHead);
    st.ret((uint32_t)(uintptr_t)t->unreliableQueues[0].pTail);
    st.ret((uint32_t)(uintptr_t)t->unreliableQueues[2].pHead);
    st.ret((uint32_t)(uintptr_t)t->freeListUnreliableNodes.pFreeHead);
    st.ret((uint32_t)(uintptr_t)*(void **)(T + 0x434)); // recycled hash node (arm 3: &hn[2])
    st.ret((uint32_t)(uintptr_t)buckets[1]);            // chain head after removal
    st.ret(hn[0].pNext ? 1u : 0u);
    st.ret((uint32_t)(*(CNetBandwidthStats *)(void *)(T + 0x148)).dwNextUpdateTick);
}

// 0x00414a40 CNetTransport_EnqueueUnreliablePacketNode (thiscall ECX=transport,
// stack {prio E+0x4, pPair E+0x8, pPacket E+0xc}, RET 0xc; asm 00414a40..b10
// THIS session): node = pop from freeListUnreliableNodes +0x230 (chain link
// at node+0x00); empty head + nBlockCount != 0 -> grow via 0x0040e0f0 (heap,
// arms pin nBlockCount = 0 instead); node NULL -> pPacket NULL ? return 0 :
// CALL 0x00410860 with the SLOT payload-4 (that slot holds the heap-node
// pointer - the layout the 0x004148e0 AllocBlock returns) then return 0;
// node != NULL: +0x08 = pPair[0], +0x0c = pPair[1] via the TEST/JZ quirk at
// 00414aa7..bb (both branches store pPair[1] - mirrored); +0x10 =
// PINNED timeGetTime + [EDI+0x228]; +0x14 = pPacket; INC word [pPacket+0x02]
// (refcount word right at the payload, cf. the 0x004107d0 gate);
// tail-append onto [EDI+prio*8+0x234/0x238] (prio 1..3 = queues[0..2]).
// The old "NOT TESTABLE (fresh timeGetTime in the compared node +0x10)"
// verdict (session 350) is REVERSED: st_ntPinTime makes the stamp
// deterministic, and all node/queue/packet memory is st.buf.
RE_SELFTEST(0x00414a40, "CNetTransport_EnqueueUnreliablePacketNode", 150)
{
    typedef SNetUnreliableQueueNodeSt *(__attribute__((thiscall)) *Fn)(CNetTransportSt *, int32_t, const uint32_t *, uint8_t *);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *T = (uint8_t *)t;

    SNetUnreliableQueueNodeSt *nodes =
        (SNetUnreliableQueueNodeSt *)st.buf(1, 2 * sizeof(SNetUnreliableQueueNodeSt));
    memset(nodes, 0, 2 * sizeof(SNetUnreliableQueueNodeSt));
    uint32_t *pair = (uint32_t *)st.buf(2, 8);
    st.fill(pair, 8);
    uint8_t *pkt = (uint8_t *)st.buf(3, 16);
    st.fill(pkt, 16);
    SNetPacketHeapNodeSt *hnode = (SNetPacketHeapNodeSt *)st.buf(4, 0x20); // +0x10 = payload slot
    memset(hnode, 0, 0x20);

    int32_t arm = (int32_t)(st.index % 6);
    int32_t prio = (int32_t)st.range(1, 3);

    switch (arm) {
    case 1: case 2: break;                             // pool empty (no grow)
    case 5:
        nodes[0].pNext = &nodes[1];                    // pop first, head -> second
        t->freeListUnreliableNodes.pFreeHead = &nodes[0];
        break;
    default:
        t->freeListUnreliableNodes.pFreeHead = &nodes[0];
        break;
    }
    t->freeListUnreliableNodes.nBlockCount = 0;        // never reach 0x0040e0f0
    t->freeListUnreliableNodes.pBlockArray = NULL;

    if (arm == 3) pair[0] = 0;                         // the JZ quirk at 00414aaa
    *(uint32_t *)((uint8_t *)t + 0x228) = st.rand();   // expire delay

    uint8_t *payload = pkt;
    if (arm == 2) {                                    // free path (0x00410860)
        payload = (uint8_t *)hnode + 0x10;
        *(uint32_t *)(payload - 4) = (uint32_t)(uintptr_t)hnode; // slot = [p-4]
        t->packetHeap.pUsedBlocksHead = hnode;
        t->packetHeap.pFreeBlocksHead = NULL;
    }

    uint32_t *q = (uint32_t *)(T + 0x234 + (size_t)prio * 8);  // {head, tail}
    if (arm == 4) {
        q[1] = (uint32_t)(uintptr_t)&nodes[1];         // existing tail
        q[0] = (uint32_t)(uintptr_t)&nodes[1];
    }

    st_ntPinTime();
    SNetUnreliableQueueNodeSt *r = st.call<Fn>(t, prio, pair, (arm == 1) ? NULL : payload);
    st_ntRestoreTime();

    st.ret((uint32_t)(uintptr_t)r);
    st.ret((uint32_t)arm);
    st.ret((uint32_t)(uintptr_t)t->freeListUnreliableNodes.pFreeHead);
    st.ret((uint32_t)q[0]);                            // queue head after
    st.ret((uint32_t)q[1]);                            // queue tail after
    if (r != NULL) {
        st.ret((uint32_t)r->bIsDirectDPID);            // +0x08 = pair[0]
        st.ret(r->dwTarget);                           // +0x0c = pair[1]
        st.ret((uint32_t)(r->dwExpireTick == ST_NT_FIXED_NOW + *(uint32_t *)(T + 0x228) ? 1u : 0u));
        st.ret((uint32_t)(r->pPacketBlock == (SNetPacketHeaderSt *)payload));
        st.ret((uint32_t)(int16_t)*(int16_t *)(payload + 2));  // refcount INCed
    } else if (arm == 2) {
        st.ret((uint32_t)(uintptr_t)t->packetHeap.pUsedBlocksHead);
        st.ret((uint32_t)(uintptr_t)t->packetHeap.pFreeBlocksHead);
    }
}

// ---- 0x00415a60 gate fixtures: file-scope STATIC (never compared), the
// g_poolGrow16 pattern; only derived values cross the st.ret() boundary ----
static CFreeListPoolSt g_poolGrow20;
static CDynArraySt     g_blkArr20;
static uint8_t         g_buf20[9 * 0x20];
static uint8_t         g_sent20;

// 0x00415a60 Net_PoolGrow20 (thiscall ECX=pool, stack {nCount}, RET 4; asm
// 00415a60..0x00415ba4 THIS session): chunk = malloc(count<<5) (00415a75);
// NULL or pBlockArray (pool+0x08) NULL -> return 0 (chunk LEAKED at both JZ
// 0x00415b9b arms - every-third-case cap like the g_poolGrow16 arm 5).
// Array fields: pData +0, nCount +4, nElemSize +8, nCapacity +0xc, nGrowBy
// +0x10. If nCount == nCapacity (00415a9c): new = (nGrowBy + nCapacity) *
// nElemSize, realloc(pData,new) (00415ab2); fail -> 0; on success pData set,
// nCapacity += nGrowBy (00415ad3), and nGrowBy != 0 zero-fills the new tail
// (00415ade..ec REP STOSD/STOSB). Slot EDI = pData + nCount*nElemSize; the
// 00415b03..11 "shift" call 0x00527ee0 is DEAD: EBP was loaded from [EBX+4]
// (nCount) at 00415a94 and the SUB at 00415afd subtracts it from itself ->
// JLE always skips (confirmed by the differential: memmove never runs).
// The 0x20-byte descriptor written into slot EDI is the STACK image
// {chunk, pool, ...} (00415b14..2b).
// nCount++ (00415b35); then the chunk is threaded as count x 0x20 nodes
// (00415b49..5f: [node] = node+0x20), [last] = pool->pFreeHead (00415b67),
// pool->pFreeHead = chunk (00415b69), return 1. nCount arg <= 0 -> the
// chain-skip arm writes the descriptor then treats the COUNT VALUE as a
// pointer (00415b7e..8a) - faults/garbage, not armed (the real caller
// 0x00414b20 only passes the growBy count > 0).
RE_SELFTEST(0x00415a60, "Net_PoolGrow20", 20)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CFreeListPoolSt *, int32_t);
    st.ignore(0x0056f920, 0x400);                      // SmartHeap block (Q52)

    int32_t arm = (int32_t)(st.index % 5);
    int32_t nCount = (int32_t)st.range(1, 4);
    int32_t oldCnt, oldCap;

    g_poolGrow20.pFreeHead = (arm == 0) ? &g_sent20 : NULL;   // verify untouched
    g_poolGrow20.nBlockCount = 1;                             // (not read here)
    g_poolGrow20.pBlockArray = (arm == 0) ? NULL : &g_blkArr20;

    g_blkArr20.nElemSize = 0x20;
    if (arm == 0 || arm == 1) {        // no realloc: headroom
        oldCnt = 0; oldCap = 8;
        g_blkArr20.pData = g_buf20; g_blkArr20.nCount = oldCnt; g_blkArr20.nCapacity = oldCap;
        g_blkArr20.nGrowBy = 2;
    } else if (arm == 2) {             // realloc(NULL, growBy*0x20)
        oldCnt = 0; oldCap = 0;
        g_blkArr20.pData = NULL; g_blkArr20.nCount = oldCnt; g_blkArr20.nCapacity = oldCap;
        g_blkArr20.nGrowBy = 2;
    } else if (arm == 3) {             // realloc(REAL block, (cap+1)*0x20), zero-fill 1 slot
        oldCnt = 4; oldCap = 4;
        g_blkArr20.pData = ST_NT_MALLOC((uint32_t)oldCap * 0x20);  // realloc needs heap
        g_blkArr20.nCount = oldCnt; g_blkArr20.nCapacity = oldCap;
        g_blkArr20.nGrowBy = 1;
    } else {                           // no realloc (cap > count)
        oldCnt = 3; oldCap = 8;
        memset(g_buf20, 0x5c, sizeof(g_buf20));
        g_blkArr20.pData = g_buf20; g_blkArr20.nCount = oldCnt; g_blkArr20.nCapacity = oldCap;
        g_blkArr20.nGrowBy = 0;
    }

    int32_t r = st.call<Fn>(&g_poolGrow20, nCount);
    st.ret((uint32_t)r);
    st.ret((uint32_t)arm);

    if (arm == 0) {                                    // leaked chunk, array untouched
        st.ret((uint32_t)(g_poolGrow20.pFreeHead == &g_sent20));
        st.ret((uint32_t)g_blkArr20.nCount);           // random untouched 0 (array never read)
        return;
    }
    uint8_t *desc = (uint8_t *)g_blkArr20.pData + (size_t)oldCnt * 0x20;   // slot = OLD nCount
    uint8_t *chunk = (uint8_t *)*(void **)(desc);               // desc.dword0 = chunk
    st.ret((uint32_t)(chunk != NULL));
    st.ret((uint32_t)(g_poolGrow20.pFreeHead == chunk));        // threaded head
    st.ret((uint32_t)(*(void **)(desc + 0x04) == &g_poolGrow20)); // desc.pool == pool
    st.ret((uint32_t)(nCount >= 2 ? (void *)(chunk + 0x20) == *(void **)chunk : 1u));
    st.ret((uint32_t)(*(void **)(chunk + (size_t)(nCount - 1) * 0x20) == NULL)); // last -> old head
    st.ret((uint32_t)g_blkArr20.nCount);                        // oldCnt + 1
    st.ret((uint32_t)g_blkArr20.nCapacity);                     // oldCap or oldCap+growBy
}

// 0x004133d0 CNetPacketDispatcher_DestroyAllHandlers (thiscall ECX=self, bare
// RET; asm 004133d0..0x00413458 THIS session): ESI=disp; EBX index 0; guard
// [ESI+0x08] (nSortedCount) <= 0 -> return. Per index E-0x4 < [ESI+0x08]
// (RE-READ at 00413444 every round, and OVERWRITTEN at 0041341d from
// pArray->nCount): arr=[ESI] (pArray); base = arr ? [arr] : 0 stored into
// [ESI+0x04] (004133f0-2 - the pSortedTable field is rewritten from pArray!);
// entry EBP/base + idx*0x0c; handler = [entry+0x08]: if non-NULL ->
// CALL [[handler]] scalar deleting dtor with PUSH 1, RET 4 (004133ff-05) then
// entry+0x08 = 0 (00413408). Then the FACTORY-MATCH quirk 00413424..3e: for
// every j < [ESI+0x08]: if entries[j]+0x04 == entries[i]+0x04 (same factory
// pointer) -> entries[j]+0x08 = 0 WITHOUT calling its dtor (orphans any
// same-factory sibling handler).
// Mock handler objects + g_stHandlerVtbl + dtor counters reused from the
// 0x00412c80/0x00410660 fixtures (g_dispDtorCalls / g_dispLastDtorFlag).
// The 0x00413360 gate instantiated these same handler objects; the dtor stub
// touches no heap. All entry/array/dispatcher memory is st.buf.
RE_SELFTEST(0x004133d0, "CNetPacketDispatcher_DestroyAllHandlers", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(CNetPacketDispatcherSt *);

    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(0, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));
    CDynArraySt *arr = (CDynArraySt *)st.buf(1, sizeof(CDynArraySt));
    memset(arr, 0, sizeof(CDynArraySt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(2, 4 * sizeof(SNetHandlerEntrySt));
    memset(entries, 0, 4 * sizeof(SNetHandlerEntrySt));
    uint32_t *objs = (uint32_t *)st.buf(3, 4 * 8);       // {vtbl, tag}
    memset(objs, 0, 4 * 8);

    int32_t arm = (int32_t)(st.index % 5);
    st.ret((uint32_t)arm);
    g_dispDtorCalls = 0;
    g_dispLastDtorFlag = 0;

    int32_t nDisp = 0, nArr = 0;
    switch (arm) {
    case 0: break;                                       // count 0 -> no-op
    case 1: nDisp = nArr = 2; break;                     // 1 handler + NULL sibling
    case 2: nDisp = nArr = 3; break;                     // factory-match orphan arm
    case 3: disp->pArray = NULL; nDisp = 2; nArr = 2; break; // NULL pArray
    default: nDisp = 3; nArr = 1; break;                 // [ESI+8] refreshed to 1
    }
    if (arm != 3) disp->pArray = arr;
    arr->pData = entries;
    arr->nCount = nArr;
    disp->nSortedCount = nDisp;
    disp->pSortedTable = entries;

    for (int i = 0; i < 4; i++) {
        objs[i * 2] = (uint32_t)(uintptr_t)&g_stHandlerVtbl; // obj +0x00 = vtbl (only +0 read)
        objs[i * 2 + 1] = (uint32_t)(0x5c00 + i);
    }
    static const uint32_t facPool[4] = {
        (uint32_t)(uintptr_t)&g_stFactories[0], (uint32_t)(uintptr_t)&g_stFactories[0],
        (uint32_t)(uintptr_t)&g_stFactories[1], (uint32_t)(uintptr_t)&g_stFactories[1],
    };
    for (int i = 0; i < 4; i++) {
        entries[i].uWireOpcode = (uint32_t)(0x20 + i * 4);
        entries[i].pfnFactory = (void *)facPool[i];      // pair up e0/e1 and e2/e3
        int32_t hv = (arm == 1 && i == 1) ? -1 : (arm == 0 ? -1 : i);
        entries[i].pHandlerObj = (hv >= 0) ? (void *)&objs[hv & 3] : NULL;
    }

    st.call<Fn>(disp);
    st.ret((uint32_t)g_dispDtorCalls);
    st.ret((uint32_t)g_dispLastDtorFlag);
    st.ret((uint32_t)(uintptr_t)disp->pSortedTable);     // rewritten from pArray->pData
    st.ret((uint32_t)disp->nSortedCount);                // rewritten from arr->nCount
    for (int i = 0; i < 4; i++) st.ret((uint32_t)(uintptr_t)entries[i].pHandlerObj);
}

// 0x00413210 CNetPlayerTable_BroadcastFullTableIfHost (thiscall ECX=table,
// bare RET 0x00413353; asm 00413210..0x00413353 THIS session): NO host test -
// gate is [EBP+0x0c] nPlayers <= 1 -> return (00413226). Lazy NetOpcodeTable
// + wireMap[7] (E-0x4 byte); transport = [EBP+0x04], dispatcher =
// [transport+0x8c]: NULL -> return. [disp+0x0c]==0 (bNeedsRebuild) skips the
// rebuild block -> straight to the search; else rebuild: pArray fields
// mirrored into disp+0x04/0x08, hooks flags +0x10/+0x14 zeroed, CALL
// 0x004133d0 (gate above), qsort(entries, n, 0x0c, cmp 0x00407850) (004132a3),
// CALL 0x00413360 (tested gate), hook-presence scan (quirk: loop EXITS once
// both +0x10/+0x14 are 1), [disp+0x0c]=0. Then 0x00410fb0
// BinarySearch(wireByte & 0xff): miss -> return; hit with entry+0x08 (handler
// object) == 0 -> return; only a hit WITH an object enters CS table+0x30 and
// CALLs sender 0x0040d270 (live-network sender, NOT armed - documented).
// CS/wire/global pins per the 0x00412b30 recipe.
// M135j (session 511) adds arms 5 and 6:
//  arm 5 "rebuild scan cluster": pArray = 2 entries with handler objs, so
//   0x004133d0 dtors them (vtable [0], PUSH 1 - StMockDtorBC counts),
//   0x00413360 re-creates them via StMockFactoryBC1/2, qsort 0x00528530
//   sorts by uWireOpcode (cmp 0x00407850), and the scan at 0x004132bb..f5
//   reads [obj+0x08]/[obj+0x0c] -> +0x10/+0x14, EXITING once both are 1
//   (obj1 has +0x08 only, obj2 has +0x0c only -> every branch of {2c1,
//   2c9, 2d0, 2d8, 2df, 2e6, 2ed} runs). The search then MISSES: the body
//   PRE-CALLS NetOpcodeTable_Initialize 0x00407520 (the same original the
//   JNZ at 0x00413233 skips today), probes the built map byte [573d3c+7],
//   frees it and clears the flag, so the function under test takes the
//   CALL 0x00407520 block 0x00413235 and rebuilds an identical map
//   (freed block reused -> same address, M135i recipe); entries carry
//   probe+1 / probe+2 -> key probe cannot match.
//  arm 6 "pArray NULL under rebuild": 0x00413262 MOV EAX,[ESI] == 0 ->
//   XOR ECX at 0x00413268, disp+0x04=0; 0x0041326e JZ -> XOR EAX at
//   0x0041327a, disp+0x08=0; 0x004133d0/0x00413360 bail on count<=0,
//   qsort(n=0) is a no-op, scan skipped, search on pSortedTable misses.
// Only 0x0041331d stays unarmed: it enters CS table+0x30 and tail-calls
// the sender 0x0040d270 for a real full-table broadcast (live network).
static int g_bcDtorCalls, g_bcFactCalls;
static void *__attribute__((thiscall)) StMockDtorBC(void *pThis, uint32_t flags)
{
    (void)pThis; (void)flags;
    g_bcDtorCalls++;
    return NULL;
}
static CNetPacketHandlerVtblSt g_bcVtbl =
    { StMockDtorBC, 0, 0, 0 };                       // only slot 0 used here
static CNetPacketHandlerSt g_bcObj1 = { &g_bcVtbl, 0, 1, 0 };  // +0x08 hook flag
static CNetPacketHandlerSt g_bcObj2 = { &g_bcVtbl, 0, 0, 1 };  // +0x0c hook flag
static void *__attribute__((thiscall)) StMockFactoryBC1(void)
{
    g_bcFactCalls++;
    return &g_bcObj1;
}
static void *__attribute__((thiscall)) StMockFactoryBC2(void)
{
    g_bcFactCalls++;
    return &g_bcObj2;
}
RE_SELFTEST(0x00413210, "CNetPlayerTable_BroadcastFullTableIfHost", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    memset(table, 0, sizeof(NetPlayerTable));
    void *transport = st.buf(1, 0x454);
    memset(transport, 0, 0x454);
    CNetPacketDispatcherSt *disp = (CNetPacketDispatcherSt *)st.buf(2, sizeof(CNetPacketDispatcherSt));
    memset(disp, 0, sizeof(CNetPacketDispatcherSt));
    SNetHandlerEntrySt *entries = (SNetHandlerEntrySt *)st.buf(3, 4 * sizeof(SNetHandlerEntrySt));
    memset(entries, 0, 4 * sizeof(SNetHandlerEntrySt));
    CDynArraySt *arr = (CDynArraySt *)st.buf(4, sizeof(CDynArraySt));
    memset(arr, 0, sizeof(CDynArraySt));

    g_bNetOpcodeTableInit_573d38 = 1;
    uint8_t *wireMap = (uint8_t *)st.buf(5, 0x20);
    st.fill(wireMap, 0x20);
    g_abyWireOpcodeTable_573d3c = wireMap;

    st.ignore(0x0056f920, 0x400);                   // SmartHeap control (arm 5)
    int32_t arm = (int32_t)(st.index % 7);
    st.ret((uint32_t)arm);

    table->unk_04 = (uint32_t)(uintptr_t)transport;
    table->unk_0c = (arm == 0) ? (uint32_t)st.range(0, 1) : (uint32_t)st.range(2, 8);

    uint32_t wireByte = (uint32_t)wireMap[7] & 0xffu;
    switch (arm) {
    case 0: case 1: break;                              // nPlayers<=1 / dispatcher NULL
    case 2:                                             // no rebuild, search MISS
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        disp->pSortedTable = entries;
        disp->nSortedCount = 2;
        entries[0].uWireOpcode = wireByte + 1;          // sorted, key absent
        entries[1].uWireOpcode = wireByte + 2;
        break;
    case 3:                                             // rebuild chain, empty pArray
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        disp->bNeedsRebuild = (int32_t)st.range(1, 3);
        disp->bHasPreSendHooks = 1;                     // scan-quirk inputs
        disp->bHasPostSendHooks = 0;
        arr->pData = entries;
        arr->nCount = 0;
        disp->pArray = arr;
        disp->pSortedTable = entries;
        disp->nSortedCount = 2;
        entries[0].uWireOpcode = wireByte + 1;
        entries[1].uWireOpcode = wireByte + 2;
        break;
    case 4:                                             // search HIT, object NULL
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        disp->pSortedTable = entries;
        disp->nSortedCount = 2;
        entries[0].uWireOpcode = wireByte;              // key present
        entries[1].uWireOpcode = wireByte + 1;
        entries[0].pHandlerObj = NULL;                  // 00413312 -> JZ, no sender
        break;
    case 5: {                                           // init CALL + scan cluster
        g_bcDtorCalls = 0; g_bcFactCalls = 0;
        // Pre-call the ORIGINAL NetOpcodeTable_Initialize (identical body on
        // both sides), probe the deterministic map byte it builds, free the
        // map, then clear the flag so the function under test runs the CALL
        // at 0x00413235 and re-allocs the SAME block (M135i recipe).
        RE_FUNC(void (*)(void), 0x00407520)();
        uint32_t probe = (uint32_t)(uintptr_t)
            ((uint8_t *)(uintptr_t)g_abyWireOpcodeTable_573d3c)[7];
        crt_free((void *)(uintptr_t)g_abyWireOpcodeTable_573d3c);
        g_abyWireOpcodeTable_573d3c = NULL;
        g_bNetOpcodeTableInit_573d38 = 0;
        st.ret(probe);

        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        disp->bNeedsRebuild = 1;
        arr->pData = entries;
        arr->nCount = 2;
        disp->pArray = arr;
        entries[0].uWireOpcode = probe + 1;             // search key probe misses
        entries[1].uWireOpcode = probe + 2;
        entries[0].pfnFactory = (void *)&StMockFactoryBC1;
        entries[1].pfnFactory = (void *)&StMockFactoryBC2;
        entries[0].pHandlerObj = &g_bcObj1;             // dtored at 0x00413403
        entries[1].pHandlerObj = &g_bcObj2;
        break;
    }
    case 6:                                             // rebuild, pArray NULL
        *(uint32_t *)((uint8_t *)transport + 0x8c) = (uint32_t)(uintptr_t)disp;
        disp->bNeedsRebuild = (int32_t)st.range(1, 3);
        disp->pArray = NULL;                            // 0x00413268 XOR ECX
        disp->pSortedTable = entries;                   // and 0x0041327a XOR EAX
        disp->nSortedCount = 2;
        entries[0].uWireOpcode = wireByte + 1;
        entries[1].uWireOpcode = wireByte + 2;
        break;
    }

    st.call<Fn>(table);
    st.ret((uint32_t)disp->bNeedsRebuild);              // 0 after a rebuild, else as set
    st.ret((uint32_t)(uintptr_t)disp->pSortedTable);    // rewritten from pArray only on rebuild
    st.ret((uint32_t)disp->nSortedCount);
    st.ret((uint32_t)disp->bHasPreSendHooks);
    st.ret((uint32_t)disp->bHasPostSendHooks);
    st.ret(table->unk_0c);
    for (int i = 0; i < 2; i++) {
        st.ret(entries[i].uWireOpcode);                 // qsort permutation (arm 3: n=0)
        st.ret((uint32_t)(uintptr_t)entries[i].pHandlerObj);
    }
    if (arm == 5) {
        st.ret((uint32_t)g_bcDtorCalls);                // 2 (both entries)
        st.ret((uint32_t)g_bcFactCalls);                // 2 (re-created)
        crt_free((void *)(uintptr_t)g_abyWireOpcodeTable_573d3c);
        g_abyWireOpcodeTable_573d3c = NULL;             // leave .data as found
    }
}

// 0x00414650 CNetTransport_SendPacketByPeerMask (thiscall ECX=transport EBX,
// stack {&peerMask E+0x4, op E+0x8, pPayload E+0xc, len E+0x10, bReliable
// E+0x14, pSeqOut E+0x18}, RET 0x18; asm 00414650..0x004148d2 + tail THIS
// session, read via the fnctx dump):
// (*&peerMask) == 0 -> return 1 immediately (00414663 -> 0x004148a5).
// bReliable != 0: seqId = ([t+0x220]==0 ? CALL 0x004149a0 : frame-0xa5),
// header size EDI=5; bReliable==0: EBP=0, EDI=5, seq stays frame.
// CALL 0x004148e0 AllocBlock(t+0x30c, len+5): NULL -> return 0 (0041474f).
// Header {size-4 word, refcount 0 word, opcode byte, payload} all inside the
// st.buf arena. pSeqOut != 0 -> [pSeqOut] = seq. [t+0x224] != 0 ->
// SINGLE-PEER: mask dword must equal one of g_dwSlotMask_5745b0 / g_5745b4 /
// g_5745b8 / g_5745bc -> index 0..3 (no match -> falls into the peer loop!);
// pair (0,-1) frame -> CALL 0x00414b20 (reliable, site 47ca) or
// 0x00414a40 (unreliable, prio = the mapped 0..3 as RAW prio, quirk noted in
// 121b), prio*8+0x234/0x238 with prio=0 = the transport fields BEFORE the
// queues (00414ada..: reads/writes t+0x234/0x238 themselves); enqueue NULL
// -> 0x00410a20 free (site 47f8) + return 0; else tail 0x0041489e CALL
// 0x00414bf0 (gated above; +0x19c > +0x1d4 skips ITS tail, +0x450 pins the
// hash-walk arm) and return 1.
// [t+0x224] == 0 OR mask unmatched -> PEER LOOP (0x00414809): iter =
// [t+0x14] (nPlayers); for EDI 0..iter-1: dpid = kNetPeerPriMask_5423f8[EDI]
// & peerMask >> kNetPeerPriShift_542438[EDI]; skip if 0; slot = CALL
// 0x00404960(t+4) (cached local-slot lookup: [+0x2c] >= 0 -> return it, no
// CS); slot == EDI -> skip; enqueue node ptr stored in the frame slot array
// [E-0x10 + 4*EDI]. After the loop: per nonzero ptr P (0x004148b4..): if
// [P-4].nRefCount word == 0 -> DEC + CALL 0x00410860(P-4-slot); THEN tail
// CALL 0x00414bf0 + return 1.
// Packet heap fixture = the 0x004148e0 gate shape (one free block over an
// st.buf arena + one pool descriptor, pool never grows). All nodes/queues
// are the st.buf transport pools; st_ntPinTime for 0x00414bf0.
RE_SELFTEST(0x00414650, "CNetTransport_SendPacketByPeerMask", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *, const uint32_t *, uint8_t, const uint8_t *, uint32_t, uint32_t, uint32_t *);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *T = (uint8_t *)t;
    uint8_t *arena = (uint8_t *)st.buf(1, 256); memset(arena, 0, 256);
    SNetPacketHeapNodeSt *fb = (SNetPacketHeapNodeSt *)st.buf(2, 0x20); memset(fb, 0, 0x20);
    SNetPacketHeapNodeSt *desc = (SNetPacketHeapNodeSt *)st.buf(3, sizeof(SNetPacketHeapNodeSt)); memset(desc, 0, sizeof(SNetPacketHeapNodeSt));
    uint8_t *pool20 = (uint8_t *)st.buf(4, 2 * 0x20); memset(pool20, 0, 2 * 0x20);   // reliable nodes at +0x254
    uint8_t *pool18 = (uint8_t *)st.buf(5, 2 * 0x18); memset(pool18, 0, 2 * 0x18);   // unreliable nodes at +0x230
    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(6, 4 * sizeof(NetPlayerSlot)); memset(slots, 0, 4 * sizeof(NetPlayerSlot));
    uint32_t *maskLoc = (uint32_t *)st.buf(7, 8);

    g_dwSlotMask_5745b0 = 0x11u; g_5745b4 = 0x22u; g_5745b8 = 0x44u; g_5745bc = 0x88u;
    *(uint32_t *)(uintptr_t)0x005423f8 = 0x00000001u;   // player 0 bit
    *(uint32_t *)(uintptr_t)0x005423fc = 0x00000002u;   // player 1 bit
    *(uint8_t  *)(uintptr_t)0x00542438 = 0;
    *(uint8_t  *)(uintptr_t)0x00542439 = 1;
    g_bNetOpcodeTableInit_573d38 = 1;
    *(uint32_t *)(uintptr_t)0x00542400 = 0;             // peer 2 always skipped
    *(uint8_t  *)(uintptr_t)0x0054243a = 0;

    int32_t arm = (int32_t)(st.index % 6);
    st.ret((uint32_t)arm);

    t->packetHeap.pRawBuffer = arena;
    t->packetHeap.freeListNodes.pFreeHead = desc;       // exactly one descriptor
    t->packetHeap.freeListNodes.nBlockCount = 0;
    t->packetHeap.freeListNodes.pBlockArray = NULL;
    t->packetHeap.pUsedBlocksHead = NULL;
    t->packetHeap.pFreeBlocksHead = fb;
    fb->pData = arena; fb->nSize = 200; fb->pNext = fb->pPrev = NULL;

    // transport views: player table at +0x04, reliable/unreliable pools
    *(uint32_t *)(T + 0x14) = 3;                        // nPlayers (peer-loop bound)
    NetPlayerTable *table = (NetPlayerTable *)(T + 0x04);
    table->slots = slots;
    table->count = 4;                                   // +0x10 scan bound
    table->localDpid = st.rand() | 1u;                  // +0x28 (unused when cache valid)
    table->localSlot = 3;                               // +0x2c >= 0 -> 0x00404960 cache arm
    slots[3].dpid = 0x1000u;
    t->freeListReliableNodes.pFreeHead = pool20;        // one node, no grow
    t->freeListReliableNodes.nBlockCount = 0;
    t->freeListReliableNodes.pBlockArray = NULL;
    t->freeListUnreliableNodes.pFreeHead = pool18;
    t->freeListUnreliableNodes.nBlockCount = 0;
    t->freeListUnreliableNodes.pBlockArray = NULL;
    *(uint32_t *)(T + 0x220) = 0;                       // seqId via 0x004149a0 (the original frame
                                                        // slot is UNINIT: a5/5a fills differ)
    *(uint32_t *)(T + 0x224) = 1;                       // single-peer gate
    uint32_t *seqcnt = (uint32_t *)st.buf(6, 8 * 4);    // pNetIdCounters view (t+0x4c)
    for (int i = 0; i < 8; i++) seqcnt[i] = st.range(0, 1000);
    *(uint32_t **)(T + 0x4c) = seqcnt;
    *(uint32_t *)(T + 0x2c) = 3;                        // localSlot >= 0: 0x004149a0 direct arm
    *(uint32_t *)(uintptr_t)0x005423b8 = 0xFFFFFFFFu;   // AND-idempotent for slot 0..3
    *(uint32_t *)(uintptr_t)0x005423bc = 0xFFFFFFFFu;
    *(uint32_t *)(uintptr_t)0x005423c0 = 0xFFFFFFFFu;
    *(uint32_t *)(uintptr_t)0x005423c4 = 0xFFFFFFFFu;
    *(uint32_t *)(T + 0x19c) = 5; *(uint32_t *)(T + 0x1d4) = 0;  // 0x00414bf0 tail skip
    *(uint32_t *)(T + 0x450) = 0;                       // 0x00414bf0 hash walk runs (frame-local itor)
    *(uint32_t *)(T + 0x44c) = 7;

    uint32_t len = st.range(1, 8);
    uint8_t op = (uint8_t)st.range(1, 0x70);
    uint32_t peerMask;
    uint32_t bReliable = (arm == 2) ? 0u : 1u;
    // arm 2 (unreliable): the original copies its UNWRITTEN frame slot
    // (00414752-5e) into [pSeqOut] -> pass NULL, that write is skipped.
    uint32_t *seqOut = (arm == 0 || arm == 2) ? NULL : maskLoc + 1;

    switch (arm) {
    case 0: peerMask = 0; break;                        // immediate return 1
    case 1: peerMask = 0x22; break;                     // single-peer reliable -> g_5745b4 -> idx 1
    case 2: peerMask = 0x11; bReliable = 0; break;      // single-peer unreliable, raw prio 0
    case 3: peerMask = 0x02; *(uint32_t *)(T + 0x224) = 0; break; // peer loop: p1 skip (slot==EDI? no: slot=3), enqueue reliable
    case 4: peerMask = 0x44; t->packetHeap.pFreeBlocksHead = NULL; break; // no free block: AllocBlock 0 (desc popped, pool stays put)
    default: peerMask = 0x01; *(uint32_t *)(T + 0x224) = 0;
            t->freeListReliableNodes.pFreeHead = NULL; break;      // peer 0, node NULL -> 0x00410a20
    }
    *maskLoc = peerMask;

    uint8_t *payload = arena + 128;                     // source copy region
    for (uint32_t i = 0; i < len; i++) payload[i] = (uint8_t)(0x30 + i);

    st.ignore(0x0056f920, 0x400);                       // iterator malloc/free (0x00414bf0)
    st_ntPinTime();
    int32_t r = st.call<Fn>(t, maskLoc, op, payload, len, bReliable, seqOut);
    st_ntRestoreTime();

    st.ret((uint32_t)r);
    st.ret((uint32_t)(*(uint16_t *)payload));           // wire size word
    st.ret((uint16_t)payload[2] == 0 ? 1u : 0u);        // fresh refcount 0 (then DEC/INC below)
    st.ret((uint32_t)payload[4]);                       // opcode byte at payload+4? no: header [p+4] = op
    st.ret((uint32_t)(uintptr_t)t->packetHeap.pUsedBlocksHead);
    st.ret((uint32_t)(uintptr_t)t->packetHeap.pFreeBlocksHead);
    st.ret((uint32_t)(uintptr_t)t->freeListReliableNodes.pFreeHead);
    st.ret((uint32_t)(uintptr_t)t->freeListUnreliableNodes.pFreeHead);
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x260));  // reliable queue head
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x23c));  // prio-0 "queue head" (quirk field)
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x238));  // prio-0 "queue tail" (quirk field)
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x244));  // prio-1 head (arm 2: raw prio maps to queue 0)
    st.ret((seqOut != NULL && *seqOut != 0) ? 1u : 0u); // [pSeqOut] written (frame 0xa5.. pattern, identical both sides)
    st.ret(*(uint32_t *)(T + 0x450));                   // 0x00414bf0 bookkeeping
    st.ret((uint32_t)(int16_t)*(int16_t *)(payload + 2));      // refcount after DEC/INC walks
}

// 0x00415010 CNetTransport_SendPacketToDPID (thiscall ECX=transport, stack
// {pDpid E+0x4, op E+0x8, pData E+0xc, dataSize E+0x10, bReliable E+0x14,
// pSeqOut E+0x18}, RET 0x18; asm 00415010..0x0041522b THIS session): CS
// enter table+0x34 (EBP=t+0x04, LEA EDI,[EBP+0x30]+4), search slots[0..
// count) for slots[i].dpid == *pDpid (0x20 stride, 00415038), CS leave,
// index ESI; index < 0 -> return 0 (00415054 JL -> 0x00415094 path with the
// fresh frame pair, still returns via the enqueue-fail/0-set tail); index
// >= 0 -> tail-call 0x00414650 (00415085) with ALL SIX args as stack-slot
// ADDRESSES: &mask = [ESI*0x10 + 0x005422c4] (per-player dpid->peerMask
// dword table!), &op, pData, &size, &bReliable, &pSeqOut-slot; the EAX of
// 4650 passes through.
// Non-found path: bReliable == 0 -> unreliable header (size+5, plain opcode,
// CALL 0x00414a40 prio 2); bReliable != 0: if [t+0x220] == 0 seqId = CALL
// 0x00409bf0(t+0x4c counters) (NOT armed - pin [t+0x220] != 0 -> E-0xc = 1,
// EDI = 9, frame seq) else frame seq; alloc 0x004148e0(+0x30c) size+9;
// opcode |0x80 + seq dword at [EAX+0x05]; enqueue 0x00414b20 pair
// {E-0x4 = *pDpid, E-0x8 = 1}; NULL node -> 0x00410860(slot ESI-4); tail
// CALL 0x00414bf0; return (node != 0).
// Fixture = the 0x00414650 gate (same packet-heap shape, pinned
// kNetPeerPriMask dwords at the 4650 end - here via the 0x5422c4 mask table
// in st.buf), +0x19c > +0x1d4 for the 0x00414bf0 skip, iterator st.ignore.
RE_SELFTEST(0x00415010, "CNetTransport_SendPacketToDPID", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(CNetTransportSt *, const uint32_t *, uint8_t, const uint8_t *, uint32_t, uint32_t, uint32_t *);

    CNetTransportSt *t = (CNetTransportSt *)st.buf(0, sizeof(CNetTransportSt));
    memset(t, 0, sizeof(CNetTransportSt));
    uint8_t *T = (uint8_t *)t;
    uint8_t *arena = (uint8_t *)st.buf(1, 256); memset(arena, 0, 256);
    SNetPacketHeapNodeSt *fb = (SNetPacketHeapNodeSt *)st.buf(2, 0x20); memset(fb, 0, 0x20);
    SNetPacketHeapNodeSt *desc = (SNetPacketHeapNodeSt *)st.buf(3, sizeof(SNetPacketHeapNodeSt)); memset(desc, 0, sizeof(SNetPacketHeapNodeSt));
    uint8_t *pool20 = (uint8_t *)st.buf(4, 2 * 0x20); memset(pool20, 0, 2 * 0x20);
    uint8_t *pool18 = (uint8_t *)st.buf(5, 2 * 0x18); memset(pool18, 0, 2 * 0x18);
    uint32_t *dwords = (uint32_t *)st.buf(6, 32);            // {mask, op, size, seqOut} + 4 counters
    memset(dwords, 0, 32);
    for (int i = 0; i < 4; i++) dwords[4 + i] = st.range(0, 1000);   // 0x004149a0 counters
    uint32_t *slotBuf = (uint32_t *)st.buf(7, 3 * 0x20);     // NetPlayerSlot x3 (stride 0x20)
    memset(slotBuf, 0, 3 * 0x20);

    // player table view at t+0x04 (CS at +0x34 = mirror cs ✓)
    NetPlayerTable *table = (NetPlayerTable *)(T + 0x04);
    table->slots = (NetPlayerSlot *)slotBuf;
    table->count = 3;
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;
    slotBuf[0 * 0x20 / 4 + 0] = 0x1000u;        // slot0 dpid
    slotBuf[1 * 0x20 / 4 + 0] = 0x1001u;        // slot1 dpid
    slotBuf[2 * 0x20 / 4 + 0] = 0x1002u;        // slot2 dpid
    // 0x005422c4 per-slot table (00415068, stride 0x10): entry+0 = POINTER to the
    // peerMask dword the tail-CALL 0x00414650 dereferences via the rewritten arg1 slot.
    *(uint32_t *)(uintptr_t)(0x005422c4 + 0x00) = (uint32_t)(uintptr_t)dwords;
    *(uint32_t *)(uintptr_t)(0x005422c4 + 0x10) = (uint32_t)(uintptr_t)dwords;
    *(uint32_t *)(uintptr_t)(0x005422c4 + 0x20) = (uint32_t)(uintptr_t)dwords;
    *(uint32_t *)((uint8_t *)table + 0x2c) = 3;   // 0x00404960 cache valid (found arms never call it; non-found reliable pins +0x220)

    g_dwSlotMask_5745b0 = 0x11u; g_5745b4 = 0x22u; g_5745b8 = 0x44u; g_5745bc = 0x88u;
    *(uint32_t *)(uintptr_t)0x005423f8 = 1; *(uint32_t *)(uintptr_t)0x005423fc = 2;
    *(uint32_t *)(uintptr_t)0x00542400 = 0;
    *(uint8_t *)(uintptr_t)0x00542438 = 0; *(uint8_t *)(uintptr_t)0x00542439 = 1;
    *(uint8_t *)(uintptr_t)0x0054243a = 0;
    g_bNetOpcodeTableInit_573d38 = 1;

    t->packetHeap.pRawBuffer = arena;
    t->packetHeap.freeListNodes.pFreeHead = desc;
    t->packetHeap.freeListNodes.nBlockCount = 0;
    t->packetHeap.freeListNodes.pBlockArray = NULL;
    t->packetHeap.pUsedBlocksHead = NULL;
    t->packetHeap.pFreeBlocksHead = fb;
    fb->pData = arena; fb->nSize = 200; fb->pNext = fb->pPrev = NULL;
    *(uint32_t *)(T + 0x14) = 3;
    t->freeListReliableNodes.pFreeHead = pool20;
    t->freeListReliableNodes.nBlockCount = 0;
    t->freeListReliableNodes.pBlockArray = NULL;
    t->freeListUnreliableNodes.pFreeHead = pool18;
    t->freeListUnreliableNodes.nBlockCount = 0;
    t->freeListUnreliableNodes.pBlockArray = NULL;
    *(uint32_t *)(T + 0x220) = 0;                       // seqId via 0x004149a0 / 0x00409bf0 (deterministic)
    *(uint32_t **)(T + 0x4c) = dwords + 4;              // pNetIdCounters view
    *(uint32_t *)(T + 0x2c) = 3;                        // localSlot >= 0 (0x004149a0 direct)
    *(uint32_t *)(uintptr_t)0x005423b8 = 0xFFFFFFFFu;   // idempotent AND globals
    *(uint32_t *)(uintptr_t)0x005423bc = 0xFFFFFFFFu;
    *(uint32_t *)(uintptr_t)0x005423c0 = 0xFFFFFFFFu;
    *(uint32_t *)(uintptr_t)0x005423c4 = 0xFFFFFFFFu;
    *(uint32_t *)(T + 0x224) = 1;                       // 4650 single-peer path
    *(uint32_t *)(T + 0x19c) = 5; *(uint32_t *)(T + 0x1d4) = 0;   // 0x00414bf0 tail skip
    *(uint32_t *)(T + 0x450) = 0; *(uint32_t *)(T + 0x44c) = 7;

    int32_t arm = (int32_t)(st.index % 6);
    st.ret((uint32_t)arm);

    uint32_t dpidVal;
    uint32_t reliable;
    switch (arm) {
    case 0: dpidVal = 0x2000; reliable = 1; break;      // not found (tail CALLs 0x00404960: cache valid)
    case 1: dpidVal = 0x1001; reliable = 1; break;      // found slot1 -> 4650 reliable mask 0x22
    case 2: dpidVal = 0x1000; reliable = 0; break;      // found slot0 -> 4650 unreliable prio(raw)1
    case 3: dpidVal = 0x1002; reliable = 1;
            t->packetHeap.pFreeBlocksHead = NULL; break;// found slot2, alloc fail
    case 4: dpidVal = 0x1001; reliable = 1;
            t->freeListReliableNodes.pFreeHead = NULL; break; // node NULL -> 0x00410860
    default: dpidVal = 0x1002; reliable = 0;
            t->freeListUnreliableNodes.pFreeHead = NULL; break; // node NULL -> 0x00410a20 via 4650
    }
    uint32_t dpid = dpidVal;
    uint8_t *pl = arena + 128;
    uint32_t len = st.range(1, 8);
    for (uint32_t i = 0; i < len; i++) pl[i] = (uint8_t)(0x40 + i);
    dwords[0] = (reliable == 1) ? ((arm == 0) ? 0x11u : (arm == 2 ? 0x11u : 0x22u)) : 0x11u;
    dwords[1] = (uint32_t)st.range(1, 0x70);            // op slot
    dwords[2] = len;

    st.ignore(0x0056f920, 0x400);
    st_ntPinTime();
    // unreliable found arms: 0041519c copies the unwritten E-0x10 frame slot -> NULL
    int32_t r = st.call<Fn>(t, &dpid, (uint8_t)dwords[1], pl, len, reliable,
                            (arm == 2 || arm == 5) ? (uint32_t *)NULL : &dwords[3]);
    st_ntRestoreTime();

    st.ret((uint32_t)r);
    st.ret(dwords[0]);                                  // mask slot (4650 may rewrite via &mask)
    st.ret((uint32_t)(uintptr_t)t->freeListReliableNodes.pFreeHead);
    st.ret((uint32_t)(uintptr_t)t->freeListUnreliableNodes.pFreeHead);
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x260));   // reliable queue head
    st.ret((uint32_t)(uintptr_t)*(uint32_t *)(T + 0x244));   // prio-2 queue head (arm 2: raw prio 1 -> +0x244)
    st.ret((uint32_t)(uintptr_t)t->packetHeap.pUsedBlocksHead);
    st.ret((uint32_t)(uintptr_t)t->packetHeap.pFreeBlocksHead);
    st.ret((uint32_t)(int16_t)*(int16_t *)(arena + 2));      // refcount word of the block
    st.ret(*(uint32_t *)(T + 0x450));
}

// CNetPlayerTable_BroadcastNameAndSyncDPlay (0x00413900, thiscall ECX=table,
// stack {nSlot}, RET 4; asm 00413900..a73 THIS session): host iff
// localSlot(+0x2c)==0 (0041390d), needs nPlayers(+0x0c)>1 (00413914), loads
// wireMap[7] BEFORE the dispatcher test (0041392c-37, stores it into its own
// arg slot - harmless, EDI keeps nSlot), handler lookup 0x00412c80 only when
// pOwner(+0x04)+0x8c != 0 (0041393f), found -> CS + Net_SendFullPlayerTable_07
// 0x0040d270 (NOT armed: live-session sender, same decision as 0x00412b30/
// 0x00412da0/0x00413210). Client: wireMap[6] (00413997-9d), dispatcher
// +0x0c bNeedsRebuild -> RebuildAndSort 0x00410660, BinarySearch 0x00410fb0
// (zeroed dispatcher -> NULL, 0x00412b30 precedent), found -> CS +
// Net_SendPlayerNameChange_06 0x0040d320 (NOT armed). Both skips land at
// 0x00413a06: iff nSlot == localSlot, CS (00413a0f), stack DPNAME
// {0x10, 0, slots[nSlot].name, ...} (00413a18-3c - the two name dwords are
// LEA ECX,[slot+4] stored twice), CALL [[table+0x00]+0x78] SetPlayerName as
// thiscall-with-4-pushed-args (ECX=this AND PUSH ECX at 00413a45: the stack
// args {this, dpid, &dn, 2}), TEST EAX/JZ -> hr != 0 retries with flags 0 and
// re-read dpid (00413a4f-62), Leave (00413a65-66). The DP object at
// table+0x00 is mocked (31-slot vtbl): the rebuilt body calls
// lpVtbl->SetPlayerName as __stdcall 4 args (net_transport.h:106) - same
// stack shape, the ECX difference is invisible to the stub. Arms: 0 client
// everything skipped; 1 host nPlayers<=1, nSlot != local (no DP); 2 host
// nPlayers>1 dispatcher NULL + DP hr 0; 3 client zeroed dispatcher + DP hr
// != 0 (retry, flags 2 then 0); 4 client zeroed dispatcher, nSlot != local.
static uint32_t g_dp3900Hr, g_dp3900Calls, g_dp3900SeenThis, g_dp3900SeenDpid;
static uint32_t g_dp3900LastFlags, g_dp3900SeenSize, g_dp3900NameEq;
static void *g_dpVtbl78[31];                 // idx 30 = slot +0x78
static void *g_dpObj78;                      // fake COM object (slot 0 = vtbl)

static uint32_t __attribute__((stdcall)) StTest_DpUnused78(void *a) { (void)a; return 0; }
static uint32_t __attribute__((stdcall)) StTest_DpSetPlayerName78(
        void *pThis, uint32_t idPlayer, SNetDPName *pName, uint32_t dwFlags)
{
    g_dp3900Calls++;
    g_dp3900SeenThis = (uint32_t)(uintptr_t)pThis;
    g_dp3900SeenDpid = idPlayer;
    g_dp3900LastFlags = dwFlags;
    g_dp3900SeenSize = pName->dwSize;
    g_dp3900NameEq = ((uint32_t)(uintptr_t)pName->lpszShortNameA ==
                      (uint32_t)(uintptr_t)pName->lpszLongNameA) ? 1u : 0u;
    return g_dp3900Hr;
}

RE_SELFTEST(0x00413900, "CNetPlayerTable_BroadcastNameAndSyncDPlay", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(NetPlayerTable *, int32_t);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;

    NetPlayerSlot *slots = (NetPlayerSlot *)st.buf(1, 8 * sizeof(NetPlayerSlot));
    st.fill(slots, 8 * sizeof(NetPlayerSlot));
    table->slots = slots;
    table->count = 8;
    for (int i = 0; i < 8; i++) slots[i].dpid = 0x1000u + (uint32_t)i;

    uint8_t *T = (uint8_t *)st.buf(2, 0x454);
    memset(T, 0, 0x454);
    table->unk_04 = (uint32_t)(uintptr_t)T;             // pOwner
    uint8_t *disp = (uint8_t *)st.buf(5, 0x14);         // CNetPacketDispatcherSt
    memset(disp, 0, 0x14);                              // +0x08 nSorted 0, +0x0c 0

    for (int i = 0; i < 31; i++) g_dpVtbl78[i] = (void *)&StTest_DpUnused78;
    g_dpVtbl78[0x78 / 4] = (void *)&StTest_DpSetPlayerName78;
    g_dpObj78 = g_dpVtbl78;
    table->owner = &g_dpObj78;                          // +0x00 DP object (00413a40)

    g_bNetOpcodeTableInit_573d38 = 1;                   // no lazy 0x00407520
    uint8_t *wireMap = (uint8_t *)st.buf(4, 0x20);
    st.fill(wireMap, 0x20);
    g_abyWireOpcodeTable_573d3c = wireMap;              // map[7]/map[6] read before
                                                        // the dispatcher tests (trap)

    int32_t arm = (int32_t)(st.index % 5);
    int32_t nSlot, nLocal;
    switch (arm) {
    case 0: nLocal = 1; nSlot = 2; break;                       // client, disp NULL
    case 1: nLocal = 0; nSlot = 3; table->unk_0c = 1; break;    // host, nPlayers<=1
    case 2: nLocal = 0; nSlot = 0; table->unk_0c = 3; break;    // host, disp NULL, DP hr 0
    case 3: nLocal = 2; nSlot = 2; *(uint32_t *)(T + 0x8c) = (uint32_t)(uintptr_t)disp;
            g_dp3900Hr = 0x887700DCu; break;                    // client, disp zeroed, DP retry
    default: nLocal = 2; nSlot = 1; *(uint32_t *)(T + 0x8c) = (uint32_t)(uintptr_t)disp; break;
    }
    table->localSlot = nLocal;
    if (arm != 3) g_dp3900Hr = 0;
    g_dp3900Calls = 0;
    g_dp3900SeenThis = 0xDEAD;
    g_dp3900SeenDpid = 0;
    g_dp3900LastFlags = 0xDEAD;
    g_dp3900SeenSize = 0;
    g_dp3900NameEq = 0;

    st.call<Fn>(table, nSlot);

    st.ret(g_dp3900Calls);                              // 0,1,2 (arm 3: hr!=0 -> retry)
    st.ret(g_dp3900LastFlags);                          // 2 after one call, 0 after retry
    st.ret(g_dp3900SeenThis == (uint32_t)(uintptr_t)&g_dpObj78);
    st.ret(g_dp3900SeenDpid);                           // == slots[nSlot].dpid
    st.ret(g_dp3900SeenSize);                           // 0x10 (00413a18)
    st.ret(g_dp3900NameEq);                             // short == long == slots+n*0x20+4
    st.ret((uint32_t)table->localSlot);                 // untouched fixture (sanity)
}

// CNetPlayerTable_ReallocateAndCopySlots (0x00413460, thiscall ECX=table,
// stack {pSrc, nNewSlotCount, nNewPlayerCount}, RET 0xc, EAX=1 always; asm
// 00413460..5b7 THIS session): CS(table+0x30) at 0x0041346f; if pSrc!=0 CALL
// 0x004135c0(table, pSrc, nNew, nNewPly) (0x00413485-8a); CMP [table+0x10] vs
// nNew (0x0041348f) - UNEQUAL -> free(old slots 0x00523220) + malloc(nNew<<5)
// 0x005230f0 and STORE the fresh pointer at +0x08 (0x004134b2): that fresh
// heap pointer lands in the compared table buffer, so that branch is NOT
// taken in this gate (nNew is PINNED equal to table->count, as the 0x00412960
// Ctor gate does). +0x0c = nNewPly unconditionally (0x004134be); pSrc==0 ->
// slot-init loop (0x004134e7: dpid=0, name[0x04]=0 byte, +0x18/+0x1c dwords
// = table+0x14) over count slots; pSrc!=0 -> REP MOVSD+MOVSB of count<<5
// bytes pSrc->slots (0x004134d1/d8). Tail (0x0041351b): iff localSlot(+0x2c)
// < 0 AND localDpid(+0x28) != 0, re-enter CS, scan slots for +0x00 ==
// localDpid, store idx (or -1 on miss 0x00413558), leave; on a HIT AND
// 0x005423b8[idx] into g_5745b4/b8/bc and leave CS. All gates deterministic
// (0x005423b8 read-only mask table, g_5745* randomised + .data-compared,
// nested CS balanced). No heap touched with nNew==count.
RE_SELFTEST(0x00413460, "CNetPlayerTable_ReallocateAndCopySlots", 150)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(NetPlayerTable *, const NetPlayerSlot *, int32_t, uint32_t);

    NetPlayerTable *table = (NetPlayerTable *)st.buf(0, sizeof(NetPlayerTable));
    st.fill(table, sizeof(NetPlayerTable));
    memset(&table->cs, 0, sizeof(CRITICAL_SECTION));
    table->cs.LockCount = -1;
    for (int i = 0; i < 4; i++) table->cb[i] = NULL;   // 0x004135c0 NULL-checks;
                                                       // st.fill garbage made the
                                                       // diff arms jump to noise

    const int maxSlots = 8;
    NetPlayerSlot *dst = (NetPlayerSlot *)st.buf(1, maxSlots * sizeof(NetPlayerSlot));
    st.fill(dst, maxSlots * sizeof(NetPlayerSlot));
    NetPlayerSlot *src = (NetPlayerSlot *)st.buf(2, maxSlots * sizeof(NetPlayerSlot));
    st.fill(src, maxSlots * sizeof(NetPlayerSlot));
    for (int i = 0; i < maxSlots; i++) {
        dst[i].dpid = 0x1000u + (uint32_t)i;
        src[i].dpid = 0x2000u + (uint32_t)i;
        dst[i].name[st.range(0, 19)] = 0;  dst[i].name[19] = 0;   // strcmp-safe for 0x004135c0
        src[i].name[st.range(0, 19)] = 0;  src[i].name[19] = 0;
    }

    g_5745b4 = st.rand(); g_5745b8 = st.rand(); g_5745bc = st.rand();

    int32_t nNew = (int32_t)st.range(1, maxSlots);      // count, PINNED into both sides
    table->slots = dst;
    table->count = nNew;                                // +0x10 (== arg2: no realloc)
    table->maxPlayers = (int32_t)st.range(0, 3);        // +0x14 fills slot +0x18/+0x1c
    uint32_t nNewPly = st.rand();                       // arg3 -> +0x0c

    int arm = (int)(st.index % 6);
    const NetPlayerSlot *pSrc;
    switch (arm) {
    case 0: pSrc = NULL; table->localSlot = -1; table->localDpid = 0; break;      // init loop, no tail
    case 1: pSrc = NULL; table->localSlot = (int32_t)st.range(0, 3); table->localDpid = 0; break;  // localSlot>=0, no tail
    case 2: pSrc = src;  table->localSlot = (int32_t)st.range(0, 3); table->localDpid = 0; break;  // 0x004135c0 + copy, no tail
    case 3: pSrc = src;  table->localSlot = -1; table->localDpid = src[2].dpid; break;             // copy, tail HIT idx 2
    case 4: pSrc = NULL; table->localSlot = -1; table->localDpid = 0x9999u; break;                 // init zeroes dpid -> MISS -> -1
    default: pSrc = src; table->localSlot = -1; table->localDpid = 0x7777u; break;                 // copy keeps 0x2002, dpid 0x7777 -> MISS
    }

    int32_t r = st.call<Fn>(table, pSrc, nNew, nNewPly);
    st.ret((uint32_t)r);                                // 1 always
    st.ret((uint32_t)table->localSlot);                 // init: -1/scan; hit idx or -1
    st.ret((uint32_t)table->unk_0c);                    // == nNewPly
    st.ret(table->count);                               // == nNew (no realloc)
    // slots after: init arms dpid[0]==0 / copy arms dpid[0]==0x2000; both read
    // the +0x18 dword mirror of table->maxPlayers
    st.ret(dst[0].dpid);
    st.ret(dst[0].unk_18[3]);
}

// RE_SELFTEST_SKIP(0x00415d50): CNetTransport_HostNewSession (thiscall, RET
// 0x18; asm 00415d50..dc5 THIS session) is glue with NO branch that avoids
// its tail: builds a 0x54 CNetSessionDesc in its own frame (Init 0x00405b50
// 00415d5a, 16-byte app-GUID block copied from arg1 at 00415d63-7b, name via
// 0x00405c80 at 00415d87, maxPlayers -> E-0x2c 00415d98, flags -> E-0x50
// 00415da0), then UNCONDITIONALLY CALL 0x0040fcc0(&desc, 1, arg5, arg6) at
// 0x00415daf - 0x0040fcc0 is itself RE_SELFTEST_SKIP (its tail CALL
// 0x0040fea0 starts the worker thread, file header) - then desc-dtor
// 0x00405c50 and return of the Open hr. Every reachable case runs the
// worker-thread path; no gate arm can bypass it.

// 0x00415fa0 CDirectPlayLobby_ScalarDeletingDtor (thiscall ECX=self, stack
// {flags byte}, RET 4, EAX = self (never compared: fresh heap ptr); asm
// 00415fa0..fc9 THIS session): pDP = [self+0x04] read BEFORE the vtable
// store (00415fa3); [self+0x00] = 0x0053b670 dtor-in-progress vtable
// (00415fa6); pDP != 0 -> CALL [[pDP]+0x08] Release(thiscall-COM: ECX=[pDP]
// vtable AND PUSH EAX at 00415fb2; the mock stub takes the stack pDP and
// RET-pops) - hr IGNORED (no Jcc after 00415fb3); flags&1 ->
// free(self) 0x00523220 at 00415fbe (UNconditional on self once flags&1 -
// fbd0 pattern: self MUST be a real SmartHeap block, obtained with the exe
// malloc thunk). Heap blocks are outside the compared range, so the freed
// arms compare through the fault-free run + statics; the vtable write is
// read back on the flags==0 arms.
static uint32_t g_dpRelCalls5fa0, g_dpRelHr5fa0;
static uint32_t __attribute__((stdcall)) StTest_DpRelease5fa0(void *pThis)
{
    (void)pThis;
    g_dpRelCalls5fa0++;
    return g_dpRelHr5fa0;
}

RE_SELFTEST(0x00415fa0, "CDirectPlayLobby_ScalarDeletingDtor", 20)
{
    typedef void *(__attribute__((thiscall)) *Fn)(CDirectPlayLobbyMi *, uint32_t);
    st.ignore(0x0056f920, 0x400);                       // SmartHeap control block

    CDirectPlayLobbyMi *self = (CDirectPlayLobbyMi *)ST_NT_MALLOC(0x14);
    st.ret((uint32_t)(self != NULL));                   // never fails at 0x14
    if (self == NULL) return;
    memset(self, 0, 0x14);

    for (int i = 0; i < 10; i++) g_dpVtblFC[i] = (void *)&StTest_DpUnusedFC;
    g_dpVtblFC[0x08 / 4] = (void *)&StTest_DpRelease5fa0;
    g_dpObjFC = g_dpVtblFC;

    int arm = (int)(st.index % 4);
    g_dpRelCalls5fa0 = 0;
    g_dpRelHr5fa0 = (st.index & 1) ? 0x88770000u : 0u;  // hr ignored by the caller
    self->pDP = (arm >= 2) ? &g_dpObjFC : NULL;

    st.call<Fn>(self, (arm == 1 || arm == 3) ? 1u : 0u);   // arms 1/3 free(self)
    if (arm == 0 || arm == 2) {
        st.ret(*(uint32_t *)self == 0x0053b670u);       // vtable store (00415fa6)
        st.ret((uint32_t)(uintptr_t)self->pDP);         // == NULL / &g_dpObjFC
    }
    st.ret(g_dpRelCalls5fa0);                           // 1 iff pDP != NULL
}

// 0x00415fd0 CDirectPlayLobby_EnumerateServiceProviders (cdecl, bare RET; asm
// 00415fd0..5a THIS session): malloc(0x18) header (00415fd3) - fail -> NULL
// (00415fdf, unreachable at 0x18); malloc(0x140) buffer (00415fe6), fail ->
// free(header) + NULL (00415ff4-ff, unreachable); header fields pData/0/0x50/
// 4/2/0 (00416001-1d); then CALL 0x00537860 DirectPlayEnumerateA(cb
// 0x00416d10, header) - REAL system DirectPlay (the game's own lobby uses
// this path; the selftest process resolves the same IAT thunk on both sides,
// so hr and the appended provider count are equal for original vs rebuilt
// within one run). hr != 0 -> free(buffer if set) + free(header) + NULL
// (0041603b-56); hr == 0 -> return the array. All pointers fresh (heap,
// outside the compared range) -> derived-only: NULL-ness, the six header
// dwords read through it and the record-count. Case count kept at 20 (real
// DP call + Q52 arena side per case). If a machine without the DirectPlay
// legacy feature gives
// a nondeterministic hr this gate reports NONDET and must be skipped there.
RE_SELFTEST(0x00415fd0, "CDirectPlayLobby_EnumerateServiceProviders", 20)
{
    typedef CDynArrayMi *(__cdecl *Fn)(void);
    st.ignore(0x0056f920, 0x400);                       // SmartHeap control block

    CDynArrayMi *a = st.call<Fn>();
    st.ret((uint32_t)(a != NULL));                      // == (EnumerateA hr == 0)
    if (a != NULL) {
        st.ret((uint32_t)(a->pData != NULL));
        st.ret((uint32_t)a->nCount);                    // providers appended (system)
        st.ret((uint32_t)a->nElemSize);                 // 0x50 (00416008)
        st.ret((uint32_t)a->nCapacity);                 // 4 (0041600f; grown past 4
                                                        // by the 0x00416d10 append
                                                        // idiom stays equal both sides)
        st.ret((uint32_t)a->nGrowBy);                   // 2 (00416016)
        st.ret((uint32_t)a->bZeroInit);                 // 0 (0041601d)
    }
}

// Mock DirectPlay COM objects for the 0x00416160 success tail. The selftest
// body patches the DirectPlayCreate import (the IAT slot 0x006004b8 that the
// exe thunk 0x00537866 = JMP [0x006004b8] dereferences; Ghidra read_memory of
// 0x00537866 THIS session gives ff 25 b8 04 60 00, and Ghidra list_segments
// puts 0x006004b8 in the rw- .idata block 0x00600000..0x006017ff). The proxy
// build's own DP_DirectPlayCreate is RE_FUNC(...,0x00537866) (net_transport.cpp
// :5251), so BOTH sides call through the same slot and the patch is symmetric;
// the body saves/restores the slot around st.call, so .idata (not a compared
// section) is left exactly as found for every other test. The mock objects
// live at fixed dinput.dll .bss addresses, identical on both sides, so the
// pointer QI writes into lobby+0x04 compares equal.
static void *g_stDp2Vtbl[16];
static void *g_stDp2Obj = g_stDp2Vtbl;             // {ptr-to-vtbl} = a COM object
static void *g_stDp3Vtbl[16];
static void *g_stDp3Obj = g_stDp3Vtbl;
static uint32_t __attribute__((stdcall)) StMock_DP2_Release(void *self) { (void)self; return 1; }
static uint32_t __attribute__((stdcall)) StMock_DP_AddRef(void *self) { (void)self; return 1; }
static uint32_t __attribute__((stdcall)) StMock_DP2_QI(void *self, const void *riid,
                                                        void **ppv) {
    (void)self; (void)riid;
    *ppv = &g_stDp3Obj;
    return 0;
}
static uint32_t __attribute__((stdcall)) StMock_DP3_Slot38(void *self, void *caps,
                                                            uint32_t flag) {
    (void)self; (void)caps; (void)flag;
    return 0;
}
static uint32_t g_stDpCreateHr;                    // returned by the patched create
static uint32_t __attribute__((stdcall)) StMock_DPCreate(const void *pguid,
                                                          void **ppOut, void *punk) {
    (void)pguid; (void)punk;
    *ppOut = &g_stDp2Obj;
    return g_stDpCreateHr;
}
// 0x00416160 CDirectPlayLobby_CreateDirectPlay3Instance (thiscall ECX=lobby,
// stack {pGuidRec, a3, a4}, RET 0xc, returns (hr==0); asm 00416160..ef THIS
// session): g_5743fc = 0 (00416170); DirectPlayCreate(rec, &arg1-slot, 0) at
// 0041617a (the out pointer re-uses arg1's stack slot); hr -> g_005743fc
// (00416183); hr != 0 -> return 0. Success tail: QI [0] with IID 0x0053b950
// into lobby+0x04 (0041619b), Release [0x08] (004161ac), QI-hr!=0 -> return,
// else per a2/a3 non-NULL write caps.dwSize 0x28 and CALL vtbl+0x38 with
// (pDP, caps, 0/1). M135j (session 511) ARMS the tail with the mock create +
// mock COM vtables above: 5 of the 7 blocks were unreachable while the create
// could only fail. Arms: createHr non-zero (block 00416183 tail), createHr==0
// with a2/a3 randomly NULL/non-NULL -> every 0041618b/b3/bb/cc/d4 branch.
RE_SELFTEST(0x00416160, "CDirectPlayLobby_CreateDirectPlay3Instance", 60)
{
    typedef uint32_t (__attribute__((thiscall)) *Fn)(CDirectPlayLobbyMi *, void *, void *, void *);
    st.ignore(0x0056f920, 0x400);                       // SmartHeap (unused here, but
                                                        // the harness arena probe runs)

    // Wire the mock vtables (slot 0 = QI, 2 = Release, 14 = +0x38 GetCaps-style).
    for (int i = 0; i < 16; i++) { g_stDp2Vtbl[i] = (void *)&StMock_DP_AddRef; g_stDp3Vtbl[i] = (void *)&StMock_DP3_Slot38; }
    g_stDp2Vtbl[0] = (void *)&StMock_DP2_QI;
    g_stDp2Vtbl[2] = (void *)&StMock_DP2_Release;
    g_stDp3Vtbl[14] = (void *)&StMock_DP3_Slot38;

    uint32_t *pIAT = (uint32_t *)(uintptr_t)0x006004b8;  // JMP [0x006004b8] target
    uint32_t savedIAT = *pIAT;
    *pIAT = (uint32_t)(uintptr_t)&StMock_DPCreate;

    CDirectPlayLobbyMi *lobby = (CDirectPlayLobbyMi *)st.buf(0, 0x14);
    st.fill(lobby, 0x14);
    lobby->pDP = NULL;
    *(uint32_t *)(uintptr_t)0x005743fc = st.rand();

    uint8_t *guid = (uint8_t *)st.buf(2, 0x10);
    st.fill(guid, 0x10);

    uint8_t *caps2 = (uint8_t *)st.buf(3, 0x28);
    uint8_t *caps3 = (uint8_t *)st.buf(4, 0x28);
    st.fill(caps2, 0x28);
    st.fill(caps3, 0x28);
    g_stDpCreateHr = (st.index % 2 == 0) ? 0u : 0x88710106u;   // success / DPERR_*
    void *a2 = st.range(0, 1) ? (void *)caps2 : NULL;
    void *a3 = st.range(0, 1) ? (void *)caps3 : NULL;

    uint32_t r = st.call<Fn>(lobby, guid, a2, a3);
    *pIAT = savedIAT;                                   // restore the .idata slot

    st.ret(r);                                          // 1 iff hr==0 (QI ok)
    st.ret(*(uint32_t *)(uintptr_t)0x005743fc);         // the DP/QI hr chain
    st.ret((uint32_t)(uintptr_t)lobby->pDP);            // mock DP3 obj on success, else 0
    st.ret(caps2 ? (uint32_t)*(uint32_t *)caps2 : 0u);  // 0x28 written iff a2 used it
    st.ret(caps3 ? (uint32_t)*(uint32_t *)caps3 : 0u);
}

// 0x00416200 CDirectPlayLobby_InitializeProviderByName (thiscall ECX=lobby,
// stack {pArray, pName, a3, a4}, RET 0x10; asm 00416200..81 THIS session):
// pArray NULL -> 0 (0041620f); nCount(+0x04) <= 0 -> 0 (00416218); per idx:
// rec = [pArray]+idx*[pArray+0x08] (EDI>=0 path 0041627a->224, never the
// negative branch), rec==0 -> next (0041622e); CRT stricmp 0x0052a470
// (rec+0x10, pName) (00416239); MATCH -> tail CALL 0x00416160(rec, a3, a4):
// ECX = saved this (slot E-0x4, 0041625c), PUSH {rec, a3, a4} (00416260-62; the
// 6160 RET 0xc pops them), 0041626d RET 0x10 propagates its value. M145-35 ARMS
// this with the 0x00416160 mocks: IAT slot 0x006004b8 -> StMock_DPCreate (patched
// and restored symmetrically; the rebuilt side's DP_DirectPlayCreate RE_FUNC
// 0x00537866 jumps through the same slot) + mock COM vtables; one record's name
// is made stricmp-equal (rec 'b' vs search 'B' -> CRT case-insensitive match).
// All-miss -> 0 (0041624a). Arms: NULL array, nCount 0,
// negative nCount, pData==NULL (idx 0 gives rec==0 -> JZ next; idx >= 1
// gives rec = idx*0x50 invalid -> stricmp faults the SAME way both sides at
// 0x0052a493 - 31 such cases accepted by the harness), and 1..4 records with
// a forced first-byte stricmp miss (rec 'A' vs name 'B'), and (arm 6) the MATCH
// arm into the mocked 0x00416160 tail.
RE_SELFTEST(0x00416200, "CDirectPlayLobby_InitializeProviderByName", 180)
{
    typedef uint32_t (__attribute__((thiscall)) *Fn)(CDirectPlayLobbyMi *, CDynArrayMi *,
                                                     const char *, void *, void *);
    CDirectPlayLobbyMi *lobby = (CDirectPlayLobbyMi *)st.buf(0, 0x14);
    st.fill(lobby, 0x14);
    CDynArrayMi *arr = (CDynArrayMi *)st.buf(1, 0x18);
    st.fill(arr, 0x18);
    DPProviderRecMi *recs = (DPProviderRecMi *)st.buf(2, 4 * sizeof(DPProviderRecMi));
    st.fill(recs, 4 * sizeof(DPProviderRecMi));
    for (int i = 0; i < 4; i++) {
        recs[i].name[st.range(0, 0x3f)] = 0;            // NUL somewhere
        recs[i].name[0] = 'A';                          // first byte != 'B' -> miss
        recs[i].unk_00[0] = st.rand();                  // GUID bytes (unused on miss)
    }
    char *nm = (char *)st.buf(3, 0x20);
    st.fill(nm, 0x20);
    nm[0] = 'B'; nm[1] = 0;                             // search string

    int arm = (int)(st.index % 7);
    arr->nElemSize = 0x50;
    arr->nCapacity = 4;
    int32_t cnt = (int32_t)st.range(1, 3);
    CDynArrayMi *pArr;
    switch (arm) {
    case 0: pArr = NULL; break;                          // 0041620f
    case 1: pArr = arr; arr->nCount = 0; break;          // 00416218 JLE
    case 2: pArr = arr; arr->nCount = -(int32_t)st.range(1, 4); break;   // JLE signed
    case 3: pArr = arr; arr->nCount = cnt; arr->pData = NULL; break;     // rec==0 -> next
    case 4: pArr = arr; arr->nCount = cnt; arr->pData = recs; break;     // all-miss
    case 5: pArr = arr; arr->nCount = 4; arr->pData = recs; break;      // full 4-record
                                                         // miss walk
    default: pArr = arr; arr->nCount = cnt; arr->pData = recs; {       // M145-35 MATCH arm:
             int m = (int)st.range(0, cnt - 1);                        // stricmp-equal rec
             recs[m].name[0] = 'b'; recs[m].name[1] = 0; }             // 'b' vs 'B' matches
             break;
    }

    // M145-35: the MATCH arm tails into 0x00416160; mock its DirectPlayCreate import
    // like the 0x00416160 gate. Patch only on arm 6: the stricmp-fault arms never
    // reach 6160, so a faulted case cannot leave the IAT slot patched.
    uint32_t *pIAT6200 = (uint32_t *)(uintptr_t)0x006004b8;   // JMP [0x006004b8]
    uint32_t savedIAT6200 = *pIAT6200;
    bool dpMocked = false;
    if (arm == 6) {
        for (int i = 0; i < 16; i++) {
            g_stDp2Vtbl[i] = (void *)&StMock_DP_AddRef;
            g_stDp3Vtbl[i] = (void *)&StMock_DP3_Slot38;
        }
        g_stDp2Vtbl[0] = (void *)&StMock_DP2_QI;
        g_stDp2Vtbl[2] = (void *)&StMock_DP2_Release;
        *pIAT6200 = (uint32_t)(uintptr_t)&StMock_DPCreate;
        g_stDpCreateHr = (st.index % 2 == 0) ? 0u : 0x88710106u;   // success / DPERR_*
        dpMocked = true;
    }

    uint32_t r = st.call<Fn>(lobby, pArr, nm, st.buf(4, 8), st.buf(5, 8));
    if (dpMocked) *pIAT6200 = savedIAT6200;             // restore the .idata slot
    st.ret(r);                        // 0; match arm: (hr==0) from the 6160 tail
    st.ret(*(uint32_t *)(uintptr_t)0x005743fc);         // hr written by 00416183
    st.ret((uint32_t)(uintptr_t)lobby->pDP);            // &g_stDp3Obj on the QI tail
}
// (thiscall ECX=self, stack {flags}, RET 4; asm 00416590..b1 THIS session):
// [self] = 0x0053b678 (00416593), then UNCONDITIONAL CALL 0x0040f9f0
// (00416599, ECX=self) = CNetTransport_Dtor, itself RE_SELFTEST_SKIP: it
// walks the Mem_Free chain over the Ctor-owned heap (hash buckets +0x444,
// the three pools' pBlockArray, the 512 KiB arena +0x30c, 5 coalesce
// buffers, DP Release via +0x88) - a fixture for that needs the 0x0040f450
// Ctor whose skip excludes it. Plus the conditional free(self) (004165a5-a6,
// fbd0-style). No arm avoids the base dtor -> skip.

// 0x00416290 CDirectPlayLobby_ReleaseDirectPlayInstance (thiscall ECX=self,
// bare RET, no stack args; asm 00416290..a8 THIS session): pDP = [self+0x04]
// (00416293); NULL -> done (00416298); CALL [[pDP]+0x08] Release(pDP pushed
// at 0041629c; hr IGNORED, no Jcc); [self+0x04] = 0 (004162a0). Mock vtable
// + same stdcall Release stub as the 0x00415fa0 gate; self is a plain
// st.buf fixture (nothing frees it).
static uint32_t g_dpRelCalls6290, g_dpRelSeenThis6290;
static uint32_t __attribute__((stdcall)) StTest_DpRelease6290(void *pThis)
{
    g_dpRelCalls6290++;
    g_dpRelSeenThis6290 = (uint32_t)(uintptr_t)pThis;
    return 0x88770011u;                                 // hr ignored by the caller
}

RE_SELFTEST(0x00416290, "CDirectPlayLobby_ReleaseDirectPlayInstance", 150)
{
    typedef void (__attribute__((thiscall)) *Fn)(CDirectPlayLobbyMi *);

    CDirectPlayLobbyMi *self = (CDirectPlayLobbyMi *)st.buf(0, 0x14);
    st.fill(self, 0x14);
    for (int i = 0; i < 10; i++) g_dpVtblFC[i] = (void *)&StTest_DpUnusedFC;
    g_dpVtblFC[0x08 / 4] = (void *)&StTest_DpRelease6290;
    g_dpObjFC = g_dpVtblFC;
    self->pDP = (st.index & 1) ? &g_dpObjFC : NULL;     // st.buf self: MUST NOT free
    g_dpRelCalls6290 = 0;
    g_dpRelSeenThis6290 = 0xDEAD;

    st.call<Fn>(self);
    st.ret(g_dpRelCalls6290);                           // 1 iff pDP != NULL
    st.ret((uint32_t)(uintptr_t)self->pDP);             // 0 after the call
    st.ret(g_dpRelSeenThis6290 == (uint32_t)(uintptr_t)&g_dpObjFC);
}

// RE_SELFTEST_SKIP(0x004162e0): CDirectPlayLobby_CreateHostTransportSession
// (thiscall ECX=lobby, 6 stack args, RET 0x18; asm 004162e0..57d THIS
// session): operator new 0x18 (0x00523420 at 004162eb) + ctor 0x004077e0
// -> session-desc holder; new 0x454 transport (00416323) -> CNetTransport_
// Ctor 0x0040f450 (itself RE_SELFTEST_SKIP: heap-everywhere) at 0041633c;
// handler-registration loop over lobby+0x0c records into the dispatcher
// (00416386..52b, realloc 0x005231c0 + memmove 0x00527ee0); then the TAIL
// CALL 0x00415d50 HostNewSession at 00416555 UNCONDITIONALLY on every
// reachable arm (the skips of the loop land there too, 00416535) - and
// 0x00415d50 is RE_SELFTEST_SKIP above (worker-thread tail via 0x0040fcc0).
// On failure the transport is deleted via vtable [0] (00416564, fresh
// pointer path); the return value IS a fresh 0x454 heap pointer (4141e0
// blocker class). No arm avoids both blockers.
