// Stratosphere rebuild - Milestone I1: the shared container structs.
//
// One canonical definition per container, merged from all local copies made by the
// rebuild replies (M029, M030, M051, M056, M058, M059, M060, M112, M113, M117, M118a/c,
// M119, M120, M121b, M122, M122b and loose AI-studio files). All copies agreed on the
// LAYOUTS; only member names differed, so the names below are canonical - replies whose
// code used other names get their references renamed during the merge step
// (tools/scripts/make_merge_packet.py), not by adding aliases here.
//
// Verification status of each struct is marked; the layouts were cross-checked against
// decomp/strat_all.asm this session where noted ("asm-checked"), otherwise they are
// AI-hypotheses from the replies - confirm against the asm when the owning milestone
// (lane M) merges. Sizes/offsets below are enforced by static_assert.
#pragma once
#include <stdint.h>
#include <stddef.h>

#pragma pack(push, 1)

// ----------------------------------------------------------------------------
// CDynArray - the game's growable array object, 0x18 bytes.
// asm-checked: InsertAt 0x00409c40 (savegame.cpp/renderqueue.cpp),
// GetElementPtr 0x004352b0, grow routine + header init at the render-queue bucket
// creation (see src/game/renderqueue.cpp comments: {elem,cap,growBy,zeroInit}).
// Reply naming variants: M112/M113 (count/elemSize/capacity/growDelta/zeroNew),
// M119 (nGrowStep), M122 (cbElem/nAlloc/nGrow, +0x14 unk), M118c "NetDynArray",
// loose file (35) SDynArray 3-field partial. Canonical names keep savegame.h's.
struct CDynArray {
    void    *pData;     // +0x00 element buffer (NULL-safe: count checks gate it)
    int32_t  nCount;    // +0x04
    int32_t  nElemSize; // +0x08 stride in bytes
    int32_t  nCapacity; // +0x0C elements the buffer holds (M122's nAlloc)
    int32_t  nGrowBy;   // +0x10 growth step in elements (0 = double)
    int32_t  bZeroInit; // +0x14 nonzero: zero the grown tail after realloc
};
static_assert(sizeof(CDynArray) == 0x18, "CDynArray size must be 0x18");
static_assert(offsetof(CDynArray, nGrowBy) == 0x10, "CDynArray::nGrowBy offset");
static_assert(offsetof(CDynArray, bZeroInit) == 0x14, "CDynArray::bZeroInit offset");

// ----------------------------------------------------------------------------
// SDynArray - same 0x18 layout as CDynArray; kept as a SEPARATE type because
// TASKS.md I1 lists it separately (replies M056, M118 call the fixup-queue arrays
// SDynArray; M056 uses m_-prefixed names, M118a plain ones, file (35) a 3-dword
// partial). NOT re-verified against the asm beyond CDynArray's own checks - if the
// M056/M118 merges show it IS the same class, collapse it into CDynArray then.
struct SDynArray {
    void    *pData;      // +0x00
    int32_t  nCount;     // +0x04
    int32_t  nElemSize;  // +0x08
    int32_t  nCapacity;  // +0x0C
    int32_t  nGrowBy;    // +0x10
    int32_t  bZeroInit;  // +0x14
};
static_assert(sizeof(SDynArray) == 0x18, "SDynArray size must be 0x18");

// ----------------------------------------------------------------------------
// CDynArrayPtrOwner - an array pointer plus an "owns the elements" flag (0x08 pair).
// asm-checked pattern: CSavePointerFixupTable (0x004c5830 ctor hook, savegame.h) is
// exactly five of these pairs {CDynArray*, bOwns}. M051 called the first field
// pHeader of a 0x08 "CDynArrayHeader" {data,count} view - that is just the head of
// the full 0x18 CDynArray, so the canonical member is a CDynArray*.
struct CDynArrayPtrOwner {
    CDynArray *pArray;    // +0x00 (M051: "pHeader" into CDynArrayHeader)
    int32_t    bIsOwner;  // +0x04 nonzero: destructor frees the array's data
};
static_assert(sizeof(CDynArrayPtrOwner) == 0x08, "CDynArrayPtrOwner size must be 0x08");

// ----------------------------------------------------------------------------
// CFreeListPool - chunked free-list pool header, 0x0c bytes.
// asm-corroborated (digest for M120, medium): 0x004120c0 CFreeListPool_Alloc pops the
// list at +0x00 or carves blockCount*stride bytes and inserts the block through
// CDynArray_InsertAt (0x00409c40) into the array at +0x08. Grow variants 0x00415780
// (0x10 nodes), 0x004158f0 (0x0c nodes), 0x00415a60 (0x20 nodes) - same shape.
// Naming variants: M112/M113 pFreeListHead/growCount/pSlabArray; M119 pFreeHead/
// nChunkCapacity/pChunksArray; M122b pFreeHead/growCount/pChunkArray; M118a defines
// the identical struct as CFreeListPool_0x7C with an SDynArray* +0x08.
struct CFreeListPool {
    void     *pFreeHead;    // +0x00 singly-linked free chunks (first dword = next)
    int32_t   nBlockCount;  // +0x04 nodes carved per grow block (M120: blockCount)
    CDynArray *pBlockArray; // +0x08 array of the raw blocks this pool owns
};
static_assert(sizeof(CFreeListPool) == 0x0C, "CFreeListPool size must be 0x0C");

// ----------------------------------------------------------------------------
// NetFreeListPool - the transport-side CFreeListPool (same 0x0c layout).
// asm-corroborated: ECX of 0x0041ab00 / 0x004120c0 (M120 reply; digest flags the
// Alloc semantics medium-confidence). M118c names it free_head/unk_04/slab_array
// with a "NetDynArray*" (the CDynArray 0x18 layout under another reply's name).
struct NetFreeListPool {
    void     *freeHead;     // +0x00
    int32_t   blockCount;   // +0x04
    CDynArray *blockArray;  // +0x08 (M118c: NetDynArray*)
};
static_assert(sizeof(NetFreeListPool) == 0x0C, "NetFreeListPool size must be 0x0C");

// ----------------------------------------------------------------------------
// SHashNode - one bucket-chain node, 0x0c bytes.
// M113/M121b name the value field "value" (M121b's snippet is truncated: it shows
// key+dwExpireTime only); M122b calls +0x04 "expireTime" (uint32); M122's copy is
// named CHashNode {key,value,next}. Layout agreed by all four replies.
// NOT independently asm-checked - verify on merge of M113/M120/M121/M122.
struct SHashNode {
    uint32_t   key;     // +0x00
    void      *value;   // +0x04 (M122b: raw uint32 expireTime)
    SHashNode *pNext;   // +0x08
};
static_assert(sizeof(SHashNode) == 0x0C, "SHashNode size must be 0x0C");

// ----------------------------------------------------------------------------
// CHashTable - bucket-array header, 0x0c bytes.
// asm-corroborated (digest): 0x00412160 CHashTable_Init - +0x08 mask is set only when
// the odd part of the requested count is 1 (power-of-two -> key & mask, else +0x00
// acts as a divisor; M122's comment). M122's table is embedded in the transport
// object, not at this+0x00 (digest M122 0x004035f0 correction).
// Naming: M113 bucketCount/ppBuckets/hashMask; M120 count/buckets/mask;
// M122b unk_00/ppBuckets/unk_08; M122 nBuckets/buckets/mask (nodes = CHashNode).
struct CHashTable {
    uint32_t   nBuckets;     // +0x00 bucket count / divisor
    SHashNode **ppBuckets;   // +0x04 array of nBuckets chain heads
    uint32_t   mask;         // +0x08 0 = modulo nBuckets, else bucket = key & mask
};
static_assert(sizeof(CHashTable) == 0x0C, "CHashTable size must be 0x0C");

// ----------------------------------------------------------------------------
// SDoublyLinkedList - intrusive list header, 0x08 bytes.
// Nodes carry their own {next,prev} at +0x00/+0x04 (e.g. M112's SNetDelayedEvent
// 0x114: pNext+0x00, pPrev+0x04, opcode +0x08). M112/M113 agree.
// NOT independently asm-checked - verify on merge of M112/M113.
struct SDoublyLinkedList {
    void *pHead; // +0x00
    void *pTail; // +0x04
};
static_assert(sizeof(SDoublyLinkedList) == 0x08, "SDoublyLinkedList size must be 0x08");

// ----------------------------------------------------------------------------
// CPtrNode / CPtrList - separately-allocated doubly-linked pointer list.
// asm-checked session 137 (I37/M051) at PopFront 0x004ad470: node reads [node+4]
// as next (004ad494), [node+8] as prev (004ad4a8/b0 stores); list fields head +0
// (004ad470), tail +4 / cursor +8 / count +0xc / cursorValid +0x10 (004ad49d..a3
// clear tail+cursor+cursorValid when the list empties). M051 reply names
// (data/next/prev, head/tail/cursor/count/cursor_valid) kept.
struct CPtrNode {
    void      *data;  // +0x00
    CPtrNode  *next;  // +0x04
    CPtrNode  *prev;  // +0x08
};
static_assert(offsetof(CPtrNode, next) == 0x04, "CPtrNode::next offset");
static_assert(offsetof(CPtrNode, prev) == 0x08, "CPtrNode::prev offset");
static_assert(sizeof(CPtrNode) == 0x0C, "CPtrNode size must be 0x0C");

struct CPtrList {
    CPtrNode  *head;         // +0x00
    CPtrNode  *tail;         // +0x04
    CPtrNode  *cursor;       // +0x08
    int32_t    count;        // +0x0c
    int32_t    cursorValid;  // +0x10 zeroed when the list empties (004ad4a3)
};
static_assert(offsetof(CPtrList, count) == 0x0c, "CPtrList::count offset");
static_assert(offsetof(CPtrList, cursorValid) == 0x10, "CPtrList::cursorValid offset");
static_assert(sizeof(CPtrList) == 0x14, "CPtrList size must be 0x14");

#pragma pack(pop)
