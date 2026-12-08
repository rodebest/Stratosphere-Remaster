// net_transport.h - the 0x454-byte network transport (Ctor 0x0040f450) and the
// types it embeds. Moved unchanged from net_transport.cpp so that d3dapp.cpp uses
// the same definition (review 4.1 / HC3, work log 11.56); d3dapp.cpp had an
// opaque copy that named only +0x04, +0x8c and +0x138. The comments are the ones
// net_transport.cpp had ("this session" = the session that wrote that file).
#pragma once

#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include "containers.h" // CFreeListPool, CHashTable
#include "mpsetup.h"    // CNetPlayerTable, CNetSessionDesc, CNetPacketDispatcher

struct CNetTransport;
struct CNetPacketDispatcher;
struct IDirectPlay3A_Re;

// 0x48-byte player table embedded at transport +0x04 (mpsetup.cpp:2794
// "ECX = session+4"). Slots are mpsetup.h's SNetPlayerTableEntry (stride 0x20).
// Field names refined THIS session (s.360, Ctor 0x00412960..9ca asm read in
// full): +0x00 is NOT a vtable - the Ctor stores its arg1 there (0x0041297d
// MOV [ESI],ECX) and the transport ctor (0x0040f460..68, repo line 496+)
// passes the IDirectPlay3A pointer as that arg; +0x04 is zeroed by the Ctor
// (0x00412983) and written by the transport itself at 0x0040f759. +0x14 =
// Ctor arg3 (transport passes -1, 0x00412986), the four callback slots +0x18..+0x24
// (Ctor zeroes them 0x004129b5..be; RegisterCallbacks 0x00412a18..2f writes
// them). nMaxPlayers +0x10 is the slot count Realloc 0x00413460 maintains
// (Ctor zeroes it 0x00412996; loop bounds 0x00412a63, 0x00411c58).
// +0x18..+0x24 hold the four player/session callbacks stored by
// CNetPlayerTable_RegisterCallbacks 0x00412a10 (0x00412a18/1f/2c/2f). The roles
// come from the P121 reply call sites (FAST PATH audit): +0x18 = context
// (passed in ECX by NotifySessionLost 0x004131f7), +0x1c = player join
// (AddPlayer 0x004130e0..f1), +0x20 = player leave (RemovePlayerByDPID
// 0x004131a9 MOV EAX,[ESI+0x20]), +0x24 = session lost (0x004131f0 MOV
// EAX,[ECX+0x24]). Slot callbacks: ECX = slot index, stack args
// (pName, nFlag, pCtx); the session-lost callback takes the context in ECX
// only. Both shapes are pinned by the st_net_transport.cpp differential
// gates for 0x00412f40/0x00413120/0x004131f0 (this session).
// CNetPlayerTable and its callback typedefs are in mpsetup.h (one definition, work
// log 11.55); +0x14 is nSlotFieldDefault there (was nRequestedMax here: the readers
// in d3dapp.cpp take it as the player number of a slot outside the table).

// DirectPlay capabilities block written by GetCaps (IDirectPlay 1998 layout
// prefix; only these 10 dwords are modelled).
struct SNetDPCaps {
    uint32_t dwSize;            // +0x00
    uint32_t dwFlags;           // +0x04
    uint32_t dwMaxBufferSize;   // +0x08
    uint32_t dwMaxQueueSize;    // +0x0c
    uint32_t dwMaxPlayers;      // +0x10
    uint32_t dwHundredBaud;     // +0x14
    uint32_t dwLatency;         // +0x18
    uint32_t dwMaxLocalPlayers; // +0x1c
    uint32_t dwHeaderLength;    // +0x20
    uint32_t dwTimeout;         // +0x24
};
static_assert(sizeof(SNetDPCaps) == 0x28, "SNetDPCaps size");

struct SNetDPName {
    uint32_t dwSize;            // +0x00
    uint32_t dwFlags;           // +0x04
    char    *lpszShortNameA;    // +0x08
    char    *lpszLongNameA;     // +0x0c
};

// IDirectPlay2 vtable (v1 order, 28 slots; only the slots this milestone
// calls are typed, the rest stay void* placeholders in slot order).
struct IDirectPlay3AVtbl_Re {
    void    *QueryInterface;                                        // +0x00
    uint32_t (__stdcall *AddRef)(IDirectPlay3A_Re *pThis);          // +0x04 (0x0040f747)
    uint32_t (__stdcall *Release)(IDirectPlay3A_Re *pThis);         // +0x08 (0x0040fa44)
    void *AddPlayerToGroup;                                         // +0x0c
    HRESULT (__stdcall *Close)(IDirectPlay3A_Re *pThis);            // +0x10
    HRESULT (__stdcall *CreateGroup)(IDirectPlay3A_Re *pThis, uint32_t *lpidGroup, SNetDPName *lpGroupName, void *lpData, uint32_t dwDataSize, uint32_t dwFlags); // +0x14 (0x0040fc64 CALL [ECX+0x14])
    HRESULT (__stdcall *CreatePlayer)(IDirectPlay3A_Re *pThis, uint32_t *lpidPlayer, SNetDPName *lpPlayerName, HANDLE hEvent, void *lpData, uint32_t dwDataSize, uint32_t dwFlags); // +0x18 (0x0040ff20 site, M119d)
    void *DeletePlayerFromGroup;                                    // +0x1c
    HRESULT (__stdcall *DestroyGroup)(IDirectPlay3A_Re *pThis, uint32_t idGroup); // +0x20 (0x0040fa34)
    HRESULT (__stdcall *DestroyPlayer)(IDirectPlay3A_Re *pThis, uint32_t idPlayer); // +0x24 (0x0040ffbd site, M119e)
    void *EnumGroupPlayers;                                         // +0x28
    void *EnumGroups;                                               // +0x2c
    // Typed for 0x004165c0 (I70 chunk 5, audit OK): EnumSessions at
    // 0x00416673..83 pushes {pList context, 0} after {&desc, dwFlags, cb
    // 0x00416e10}; EnumPlayers pushes {guidInst, cb 0x00416f30, pPlayerArr,
    // 0xa0}.
    HRESULT (__stdcall *EnumPlayers)(IDirectPlay3A_Re *pThis, const GUID *lpGuidSession, void *lpCallback, void *lpContext, uint32_t dwFlags); // +0x30
    HRESULT (__stdcall *EnumSessions)(IDirectPlay3A_Re *pThis, const CNetSessionDesc *lpSDesc, uint32_t dwFlags, void *lpCallback, void *lpContext, uint32_t dwTail); // +0x34
    HRESULT (__stdcall *GetCaps)(IDirectPlay3A_Re *pThis, SNetDPCaps *lpDPCaps, uint32_t dwFlags); // +0x38 (0x0040fd10/0x0040fd70 sites, M119d)
    void *GetGroupData;                                             // +0x3c
    void *GetGroupName;                                             // +0x40
    void *GetMessageCount;                                          // +0x44
    void *GetPlayerAddress;                                         // +0x48
    HRESULT (__stdcall *GetPlayerCaps)(IDirectPlay3A_Re *pThis, uint32_t idPlayer, SNetDPCaps *lpPlayerCaps, uint32_t dwFlags); // +0x4c (0x00410bb4 CALL [ECX+0x4c], M119 flush queue)
    void *GetPlayerData;                                            // +0x50
    void *GetPlayerName;                                            // +0x54
    void *GetSessionDesc;                                           // +0x58
    void *Initialize;                                               // +0x5c
    HRESULT (__stdcall *Open)(IDirectPlay3A_Re *pThis, const CNetSessionDesc *lpSDesc, uint32_t dwFlags); // +0x60 (0x0040fcef site, M119d)
    void *Receive;                                                  // +0x64
    HRESULT (__stdcall *Send)(IDirectPlay3A_Re *pThis, uint32_t idFrom, uint32_t idTo, uint32_t dwFlags, void *lpData, uint32_t dwDataSize); // +0x68 (0x00410b8c CALL [ECX+0x68], M119 flush queue)
    // IDirectPlay2 v1 tail (slots 27-30); SetPlayerName is the +0x78 slot called
    // by CNetPlayerTable_BroadcastNameAndSyncDPlay 0x00413900 (CALL [EDX+0x78]
    // 0x00413a48, asm read THIS session): SetPlayerName(idPlayer, LPDPNAME, dwFlags).
    void *SetGroupData;                                           // +0x6c
    void *SetGroupName;                                           // +0x70
    void *SetPlayerData;                                          // +0x74
    HRESULT (__stdcall *SetPlayerName)(IDirectPlay3A_Re *pThis, uint32_t idPlayer, SNetDPName *lpPlayerName, uint32_t dwFlags); // +0x78
};
struct IDirectPlay3A_Re {
    IDirectPlay3AVtbl_Re *lpVtbl;
};

// 0x84-byte per-frame send statistics block at transport +0x148;
// CNetBandwidthStats_Clear (0x0040f990) zeroes +0x00..+0x48 only (asm-checked
// this session: 19 MOV [ECX+..],EAX + bare RET).
struct CNetBandwidthStats {
    uint32_t nPacketsSent;          // +0x00
    uint32_t unk_04;
    uint32_t nBytesSentThisFrame;   // +0x08
    uint32_t unk_0c;
    uint32_t unk_10;
    uint32_t unk_14;
    uint32_t unk_18;
    uint32_t unk_1c;
    uint32_t unk_20;
    uint32_t unk_24;
    uint32_t unk_28;
    uint32_t unk_2c;
    uint32_t unk_30;
    uint32_t unk_34;
    uint32_t unk_38;
    uint32_t unk_3c;
    uint32_t unk_40;
    uint32_t unk_44;
    uint32_t unk_48;                // +0x48 (last zeroed dword)
    uint32_t dwNextUpdateTick;      // +0x4c
    uint32_t dwLastUpdateTick;      // +0x50
    uint32_t nBytesPerSec;          // +0x54
    uint8_t  unk_58[0x14];          // +0x58
    uint32_t dwAccumTimeMs;         // +0x6c
    uint32_t dwAccumBytes;          // +0x70
    uint8_t  unk_74[0x0c];          // +0x74
    uint32_t unk_80;                // +0x80
};
static_assert(sizeof(CNetBandwidthStats) == 0x84, "CNetBandwidthStats size");
static_assert(offsetof(CNetBandwidthStats, unk_48) == 0x48, "CNetBandwidthStats::unk_48");
static_assert(offsetof(CNetBandwidthStats, dwNextUpdateTick) == 0x4c, "CNetBandwidthStats::dwNextUpdateTick");
static_assert(offsetof(CNetBandwidthStats, nBytesPerSec) == 0x54, "CNetBandwidthStats::nBytesPerSec");
static_assert(offsetof(CNetBandwidthStats, dwAccumTimeMs) == 0x6c, "CNetBandwidthStats::dwAccumTimeMs");
static_assert(offsetof(CNetBandwidthStats, dwAccumBytes) == 0x70, "CNetBandwidthStats::dwAccumBytes");
static_assert(offsetof(CNetBandwidthStats, unk_80) == 0x80, "CNetBandwidthStats::unk_80");

// One packet-block record in the transport's own 512 KiB packet heap.
struct SNetPacketHeapNode {
    uint8_t           *pData;   // +0x00
    uint32_t           nSize;   // +0x04
    SNetPacketHeapNode *pNext;  // +0x08
    SNetPacketHeapNode *pPrev;  // +0x0c
};
static_assert(sizeof(SNetPacketHeapNode) == 0x10, "SNetPacketHeapNode size");

struct SNetPacketHeader {
    int16_t nSize;      // +0x00
    int16_t nRefCount;  // +0x02
};
static_assert(sizeof(SNetPacketHeader) == 0x04, "SNetPacketHeader size");

struct CNetPacketHeap {
    uint8_t           *pRawBuffer;      // +0x00 (transport +0x30c)
    CFreeListPool      freeListNodes;   // +0x04 (transport +0x310; 0x20-node blocks)
    SNetPacketHeapNode *pFreeBlocksHead; // +0x10 (transport +0x31c)
    SNetPacketHeapNode *pUsedBlocksHead; // +0x14 (transport +0x320)
};
static_assert(sizeof(CNetPacketHeap) == 0x18, "CNetPacketHeap size");
static_assert(offsetof(CNetPacketHeap, pRawBuffer) == 0x00, "CNetPacketHeap::pRawBuffer");
static_assert(offsetof(CNetPacketHeap, freeListNodes) == 0x04, "CNetPacketHeap::freeListNodes");
static_assert(offsetof(CNetPacketHeap, pFreeBlocksHead) == 0x10, "CNetPacketHeap::pFreeBlocksHead");
static_assert(offsetof(CNetPacketHeap, pUsedBlocksHead) == 0x14, "CNetPacketHeap::pUsedBlocksHead");

struct SNetUnreliableQueueNode {
    SNetUnreliableQueueNode *pNext;         // +0x00
    SNetUnreliableQueueNode *pPrev;         // +0x04
    int32_t                  bIsDirectDPID; // +0x08
    uint32_t                 dwTarget;      // +0x0c
    uint32_t                 dwExpireTick;  // +0x10
    SNetPacketHeader        *pPacketBlock;  // +0x14
};
static_assert(sizeof(SNetUnreliableQueueNode) == 0x18, "SNetUnreliableQueueNode size");

struct SNetQueueList {
    SNetUnreliableQueueNode *pHead; // +0x00
    SNetUnreliableQueueNode *pTail; // +0x04
};
static_assert(sizeof(SNetQueueList) == 0x08, "SNetQueueList size");

// reliableRetryQueue (+0x260) node: the first six fields match
// SNetUnreliableQueueNode, plus retry bookkeeping. The +0x1c field is read-
// modified-incremented at 0x00411498..9c (flush asm read IN FULL this session),
// so the node occupies at least 0x20. NOTE: the CFreeListPool at +0x254 threads
// 0x10-byte slots (0x004120c0 body landed s.359) while nodes here use fields
// through +0x1c - the enqueue site that sizes these nodes is not rebuilt yet;
// this file only touches them through 0x00401d80/0x0041ab00, which never read
// a size.
struct SNetRetryQueueNode {
    SNetRetryQueueNode *pNext;           // +0x00
    SNetRetryQueueNode *pPrev;           // +0x04
    int32_t             bIsDirectDPID;   // +0x08
    int32_t             nTarget;         // +0x0c slot index (-1 = all peers) or DPID
    uint32_t            dwNextRetryTick; // +0x10 (CMP/JA against now at 0x00411145..4a)
    SNetPacketHeader   *pPacketBlock;    // +0x14
    uint32_t            unk_18;          // +0x18
    int32_t             nRetryCount;     // +0x1c (INC at 0x00411498 only on the
                                         // NON-guaranteed path)
};
static_assert(sizeof(SNetRetryQueueNode) == 0x20, "SNetRetryQueueNode size");
static_assert(offsetof(SNetRetryQueueNode, dwNextRetryTick) == 0x10, "SNetRetryQueueNode::dwNextRetryTick");
static_assert(offsetof(SNetRetryQueueNode, pPacketBlock) == 0x14, "SNetRetryQueueNode::pPacketBlock");
static_assert(offsetof(SNetRetryQueueNode, nRetryCount) == 0x1c, "SNetRetryQueueNode::nRetryCount");

// Coalescing send buffer, 0x20 bytes. Offsets +0x04/+0x08/+0x0c/+0x10/+0x14/
// +0x18/+0x1c pinned by the flush gate + success-inline-reset reads/stores in
// 0x004114c0 (asm read THIS session: 004114e5/004114f4-fc/00411503-0a/00411518-
// 521/00411530-4d and the loop sites 0041157f-004115a6/004115ee/0x004116f7).
struct SCoalesceSendBuffer {
    void    *pBuffer;        // +0x00 packet data (starts with the bundle header)
    uint8_t *pBundleHdr;     // +0x04 header view; SIGNED word packet count at [hdr+1]
    uint32_t nCapacity;      // +0x08
    int32_t  nOffset;        // +0x0c bytes used (3 = bundle header after a reset)
    int32_t  nRemaining;     // +0x10 (nCapacity - 3 at the 0x00411530 inline reset)
    int32_t  nFlushThreshold;// +0x14 flush when nOffset >= this (004114f7)
    int32_t  nPendingFails;  // +0x18 Reset once it exceeds 0x10 (00411521)
    uint32_t dwDeadlineTick; // +0x1c now + 0x21 (33 ms) at every reset
};
static_assert(sizeof(SCoalesceSendBuffer) == 0x20, "SCoalesceSendBuffer size");
static_assert(offsetof(SCoalesceSendBuffer, pBundleHdr) == 0x04, "SCoalesceSendBuffer::pBundleHdr");
static_assert(offsetof(SCoalesceSendBuffer, nCapacity) == 0x08, "SCoalesceSendBuffer::nCapacity");
static_assert(offsetof(SCoalesceSendBuffer, nOffset) == 0x0c, "SCoalesceSendBuffer::nOffset");
static_assert(offsetof(SCoalesceSendBuffer, nRemaining) == 0x10, "SCoalesceSendBuffer::nRemaining");
static_assert(offsetof(SCoalesceSendBuffer, nFlushThreshold) == 0x14, "SCoalesceSendBuffer::nFlushThreshold");
static_assert(offsetof(SCoalesceSendBuffer, nPendingFails) == 0x18, "SCoalesceSendBuffer::nPendingFails");
static_assert(offsetof(SCoalesceSendBuffer, dwDeadlineTick) == 0x1c, "SCoalesceSendBuffer::dwDeadlineTick");

// duplicate-sequenced-packet filter: hash HEADER is containers.h CHashTable
// (0x00412160 CHashTable_Init gets ECX = transport+0x440 = &hash, asm-verified
// this session at 0x0040f5c7; nodes are containers.h SHashNode {key, expire
// tick, next}).
struct CNetSeqIdHashTable {
    CFreeListPool freeListNodes;   // +0x00 (transport +0x434; 0x10-node blocks)
    CHashTable    hash;            // +0x0c (transport +0x440: nBuckets/ppBuckets/mask)
    uint32_t      dwPurgeInterval; // +0x18 (transport +0x44c; ctor stores 0x1d4c0=120000)
    uint32_t      dwNextPurgeTick; // +0x1c (transport +0x450)
};
static_assert(sizeof(CNetSeqIdHashTable) == 0x20, "CNetSeqIdHashTable size");
static_assert(offsetof(CNetSeqIdHashTable, hash) == 0x0c, "CNetSeqIdHashTable::hash");
static_assert(offsetof(CNetSeqIdHashTable, dwPurgeInterval) == 0x18, "CNetSeqIdHashTable::dwPurgeInterval");

// Per-player ack record, 0x43 bytes: an array of 4 at transport +0x324
// (digest M120 "ack records 0x43 at +0x324 stride 0x43"). The
// FlushPendingAckBatchesAllPlayers body (0x00411d80, asm read IN FULL this
// session) reads the count as the WORD [self+idx*0x43+0x325] (0x00411db0,
// cleared to 0 at 0x00411e89/0x00411f58 after a successful send) and the
// single-ack sequence number as the DWORD at [self+idx*0x43+0x327]
// (0x00411de5) - so opcode byte +0x00, SIGNED count word +0x01, seq dwords
// from +0x03 (count*4 bytes; the 0x43 size caps count at 16).
#pragma pack(push, 1)
struct SNetAckRecord {
    uint8_t  bOpcode;      // +0x00 wire opcode (sent as byte 0 of a multi-ack batch)
    int16_t  nAckCount;    // +0x01 pending ack dwords (0 = nothing to flush)
    uint8_t  abSeq[0x40];  // +0x03 count*4 sequence-number dwords
};
#pragma pack(pop)
static_assert(sizeof(SNetAckRecord) == 0x43, "SNetAckRecord size");
static_assert(offsetof(SNetAckRecord, nAckCount) == 0x01, "SNetAckRecord::nAckCount");
static_assert(offsetof(SNetAckRecord, abSeq) == 0x03, "SNetAckRecord::abSeq");

// The 0x454-byte transport object the 0x0040f450 Ctor builds (see file header
// NAMING FLAG: same object as mpsetup.h CNetSession up to +0x100).
struct CNetTransport {
    void                  *vtable;                    // +0x000 (0x0053b5d8 set by the Ctor 0x0040f5ed, Dtor 0x0040f9f5)
    CNetPlayerTable        playerTable;               // +0x004
    uint8_t                quantTable[0x08];          // +0x04c (mpsetup.h: pNetIdCounters)
    uint8_t                keepAliveTimer[0x34];      // +0x054 (CNetKeepAliveTimer_Init 0x004072d0)
    IDirectPlay3A_Re      *pDirectPlay3;              // +0x088
    CNetPacketDispatcher  *pPacketDispatcher;         // +0x08c (mpsetup.h: pPacketDispatcher)
    uint32_t               dwKeepAliveParam;          // +0x090
    CNetSessionDesc        sessionDesc;               // +0x094 (0x54, CNetSessionDesc_Init 0x00405b50)
    SNetDPCaps             dpCapsUnreliable;          // +0x0e8 (0x28)
    SNetDPCaps             dpCapsReliable;            // +0x110 (0x28)
    int32_t                bIsHost;                   // +0x138
    int32_t                nMaxPacketSize;            // +0x13c
    int32_t                nMaxUnreliablePayload;     // +0x140
    int32_t                nMaxReliablePayload;       // +0x144
    CNetBandwidthStats     bandwidthStats;            // +0x148 (0x84)
    uint32_t               dpidDummyGroup;            // +0x1cc (ctor stores 0 at 0x0040f751)
    int32_t                nSendQueueBackoffThreshold;// +0x1d0
    uint32_t               nMaxBytesPerSec;           // +0x1d4
    uint32_t               dwSendBackoffUntilTick;    // +0x1d8
    int32_t                nUpdateRecursionGuard;     // +0x1dc (ctor zeroes at 0x0040f8dd)
    void                  *pRecvRingBufferStart;      // +0x1e0 (ctor zeroes 0x0040f8cb)
    void                  *pRecvRingBufferHead;       // +0x1e4
    uint32_t               unk_1e8;                   // +0x1e8
    int32_t                nRecvQueuedPackets;        // +0x1ec (ctor zeroes 0x0040f8d1)
    int32_t                nRecvQueuedBytes;          // +0x1f0 (ctor zeroes 0x0040f8d7)
    HANDLE                 hRecvEvent;                // +0x1f4 (ctor NULL 0x0040f8ad)
    uintptr_t              hWorkerThread;             // +0x1f8 (ctor -1 0x0040f8b4)
    int32_t                bWorkerThreadRunning;      // +0x1fc
    int32_t                bWorkerThreadExitRequested;// +0x200 (Dtor stores 1 at 0x0040fa0f)
    CRITICAL_SECTION       csRecvQueue;               // +0x204 (InitializeCriticalSection via [0x00600588] 0x0040f8be)
    uint32_t               unk_21c;                   // +0x21c (ctor zeroes 0x0040f8c5)
    int32_t                bUseGuaranteedSend;        // +0x220 (MOV ECX,[ESI+0x220] + TEST,
                                                      // 0x004111a2, reliable retry flush s.361)
    int32_t                nCapsFlagsBit0;            // +0x224 (InitSendBuffers 0x004141e0:
                                                      // dpCapsUnreliable.dwFlags(+0xec) & 1,
                                                      // 0x004141e9/1f9/1fc, asm read s.365;
                                                      // consumer not yet reverse-engineered)
    int32_t                nLatencyScaled228;         // +0x228 (InitSendBuffers: dpCapsUnreliable
                                                      // .dwLatency(+0x100)*3, else 200 -
                                                      // 0x00414202..2e, s.365)
    int32_t                nRetryIntervalMs;          // +0x22c (ADD EAX,[ESI+0x22c] 0x0041148f,
                                                      // added to a fresh timeGetTime at +0x10)
    CFreeListPool          freeListUnreliableNodes;   // +0x230 (0x10 nodes of 0x18)
    SNetQueueList          unreliableQueues[3];       // +0x23c
    CFreeListPool          freeListReliableNodes;     // +0x254 (0x10 nodes of 0x18)
    SNetQueueList          reliableRetryQueue;        // +0x260
    int32_t                bCoalesceEnabled;          // +0x268
    SCoalesceSendBuffer    coalesceBuffers[5];        // +0x26c (5 x 0x20 -> +0x30c)
    CNetPacketHeap         packetHeap;                // +0x30c (0x18)
    SNetAckRecord          ackRecords[4];             // +0x324 (4 x 0x43 -> +0x430;
                                                      // asm 0x00411db0/0x00411de5,
                                                      // read IN FULL this session)
    int32_t                nMaxAckBundles;            // +0x430 (InitSendBuffers: (nMaxPacketSize-3)>>2
                                                      // clamped to 0x10, 0x00414320..37, s.365)
    CNetSeqIdHashTable     seqIdHashTable;            // +0x434 (0x20 -> +0x454)
};
static_assert(sizeof(CNetTransport) == 0x454, "CNetTransport size");
static_assert(offsetof(CNetTransport, playerTable) == 0x004, "CNetTransport::playerTable");
static_assert(offsetof(CNetTransport, quantTable) == 0x04c, "CNetTransport::quantTable");
static_assert(offsetof(CNetTransport, keepAliveTimer) == 0x054, "CNetTransport::keepAliveTimer");
static_assert(offsetof(CNetTransport, pDirectPlay3) == 0x088, "CNetTransport::pDirectPlay3");
static_assert(offsetof(CNetTransport, pPacketDispatcher) == 0x08c, "CNetTransport::pPacketDispatcher");
static_assert(offsetof(CNetTransport, dwKeepAliveParam) == 0x090, "CNetTransport::dwKeepAliveParam");
static_assert(offsetof(CNetTransport, sessionDesc) == 0x094, "CNetTransport::sessionDesc");
static_assert(offsetof(CNetTransport, dpCapsUnreliable) == 0x0e8, "CNetTransport::dpCapsUnreliable");
static_assert(offsetof(CNetTransport, dpCapsReliable) == 0x110, "CNetTransport::dpCapsReliable");
static_assert(offsetof(CNetTransport, bandwidthStats) == 0x148, "CNetTransport::bandwidthStats");
static_assert(offsetof(CNetTransport, dpidDummyGroup) == 0x1cc, "CNetTransport::dpidDummyGroup");
static_assert(offsetof(CNetTransport, nUpdateRecursionGuard) == 0x1dc, "CNetTransport::nUpdateRecursionGuard");
static_assert(offsetof(CNetTransport, pRecvRingBufferStart) == 0x1e0, "CNetTransport::pRecvRingBufferStart");
static_assert(offsetof(CNetTransport, nRecvQueuedPackets) == 0x1ec, "CNetTransport::nRecvQueuedPackets");
static_assert(offsetof(CNetTransport, nRecvQueuedBytes) == 0x1f0, "CNetTransport::nRecvQueuedBytes");
static_assert(offsetof(CNetTransport, hRecvEvent) == 0x1f4, "CNetTransport::hRecvEvent");
static_assert(offsetof(CNetTransport, hWorkerThread) == 0x1f8, "CNetTransport::hWorkerThread");
static_assert(offsetof(CNetTransport, bWorkerThreadExitRequested) == 0x200, "CNetTransport::bWorkerThreadExitRequested");
static_assert(offsetof(CNetTransport, csRecvQueue) == 0x204, "CNetTransport::csRecvQueue");
static_assert(offsetof(CNetTransport, unk_21c) == 0x21c, "CNetTransport::unk_21c");
static_assert(offsetof(CNetTransport, bUseGuaranteedSend) == 0x220, "CNetTransport::bUseGuaranteedSend");
static_assert(offsetof(CNetTransport, nCapsFlagsBit0) == 0x224, "CNetTransport::nCapsFlagsBit0");
static_assert(offsetof(CNetTransport, nLatencyScaled228) == 0x228, "CNetTransport::nLatencyScaled228");
static_assert(offsetof(CNetTransport, nMaxAckBundles) == 0x430, "CNetTransport::nMaxAckBundles");
static_assert(offsetof(CNetTransport, nRetryIntervalMs) == 0x22c, "CNetTransport::nRetryIntervalMs");
static_assert(offsetof(CNetTransport, freeListUnreliableNodes) == 0x230, "CNetTransport::freeListUnreliableNodes");
static_assert(offsetof(CNetTransport, unreliableQueues) == 0x23c, "CNetTransport::unreliableQueues");
static_assert(offsetof(CNetTransport, freeListReliableNodes) == 0x254, "CNetTransport::freeListReliableNodes");
static_assert(offsetof(CNetTransport, reliableRetryQueue) == 0x260, "CNetTransport::reliableRetryQueue");
static_assert(offsetof(CNetTransport, coalesceBuffers) == 0x26c, "CNetTransport::coalesceBuffers");
static_assert(offsetof(CNetTransport, packetHeap) == 0x30c, "CNetTransport::packetHeap");
static_assert(offsetof(CNetTransport, ackRecords) == 0x324, "CNetTransport::ackRecords");
static_assert(offsetof(CNetTransport, seqIdHashTable) == 0x434, "CNetTransport::seqIdHashTable");
