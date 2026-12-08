// Stratosphere rebuild - net opcode table, keep-alive helpers and packet senders
// (M116 reply -> src/game/net_opcodes.cpp; I65 chunk 1: 0x00407430, 0x00407450,
//  0x00407520, 0x004077e0, 0x004081d0, 0x00408430, 0x00408740).
//
// Status (updated by M136z, 2026-11-24): every blind RE_REPLACE function in this
// file now has a mock-backed RE_SELFTEST in src/selftest/st_net_opcodes.cpp; the
// "not self-testable" notes on the individual functions below are history.
// Original note: 0x00407430/0x00407450 were RE_SELFTESTed; the other five were not
// (heap: 0x00407520/0x004077e0 call 0x005230f0; DirectPlay transport: the three senders
// tail-call 0x00414650) and were each read IN FULL against the Ghidra disassembly of
// their body THIS session (2026-11-04) - every comment address below is from that asm.
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../core/re.h"
#include "cursor.h"      // imp_timeGetTime (IAT slot 0x006007b0)
#include "mpsetup.h"     // CNetSession, SNetPlayerTableEntry
#include "containers.h"  // CDynArray, CHashTable, SHashNode
#include "strat.h"       // Mem_Free (0x00523220)
#include "component.h"   // CFortress (componentCount/components3d90/field178), CFortressComponent (def/energy)
#include "vfs.h"         // CVirtualFile / CVirtualFileVtbl (Tell +0x0c, Seek +0x10, Read +0x20, Write +0x2c)
#include "../data/globals.h"
#include "x87.h"   // M142e: x87_ftol mirrors CALL 0x005283d0

// ---------------------------------------------------------------------------
// callees (conventions seen in decomp/Ghidra asm THIS session)
// ---------------------------------------------------------------------------
#define CRT_malloc crt_malloc  // M124i bridge (was RE_FUNC at 0x005230f0)  // // font.cpp:23 idiom; PUSH n/CALL/ADD ESP,4 at 0x00407525..39 / 0x004077e5..f0
#define CRT_memmove crt_memmove  // M124i bridge (was RE_FUNC at 0x00527ee0)  // // 3 pushes + CALL 0x00407590 + ADD ESP,0xC at 0x0040759a
#define CRT_qsort crt_qsort  // M124i bridge (was RE_FUNC at 0x00528530)  // // 4 pushes + CALL 0x00407553 + ADD ESP,0x10 at 0x0040755d
// 128-fix-8a (session 317): standalone rebuild of the same comparator (asm read
// THIS session from the pack dump, 00407620..7632 complete):
//   MOV ECX,[ESP+4]; XOR EAX,EAX; XOR EDX,EDX; MOV AL,[ECX]; MOV ECX,[ESP+8];
//   MOV DL,[ECX]; SUB EAX,EDX; RET
// = zero-extended byte0 difference, RET 0 (cdecl, caller pops; qsort compares the
// sign). Under STRAT_STANDALONE the qsort call below takes &Fn.
#ifdef STRAT_STANDALONE
static int __cdecl NetOpcode_CompareFirstByte(const void *a, const void *b)
{
    return (int)((uint32_t)*(const uint8_t *)a - (uint32_t)*(const uint8_t *)b); // 0x00407624..30
}
#else
#define NetOpcode_CompareFirstByte RE_FUNC(int (__cdecl *)(const void *, const void *), \
        0x00407620) // PUSH 0x407620 at 0x00407546
#endif

#define CNetTransport_SendPacketByPeerMask \
    RE_FUNC(int (__thiscall *)(void *, const void *, uint8_t, const void *, uint32_t, int, int), 0x00414650)
// net_sync.cpp:162 idiom. 6-push shapes confirmed THIS session at 0x00408210,
// 0x004084f2 and 0x00408782: stack order (extra, reliable, len, data, op, &mask)
// pushed left-to-right -> callee sees (&mask, op, data, len, reliable, extra).

// ---------------------------------------------------------------------------
// globals
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// CNetKeepAliveTimer (0x34): mpsetup.h (one definition, work log 11.57). The
// +0x24..+0x30 words are the per-peer "last heard" stamps used by the two functions
// below.
// ---------------------------------------------------------------------------

// 0x00407430: __attribute__((thiscall))(CNetKeepAliveTimer *ECX, int slot [ESP+8]),
// RET 0x4 at 0x0040744c. Alive iff lastHeard[slot] + timeoutClient >= timeGetTime()
// (unsigned; 0x00407447 CMP EDX,EAX / SBB EAX,EAX / INC EAX).
int __attribute__((thiscall)) CNetKeepAliveTimer_IsPeerAlive(CNetKeepAliveTimer *self, int slot)
{
    uint32_t now = imp_timeGetTime();                                // 0x00407433 CALL [0x006007b0]
    uint32_t deadline = self->lastHeard[slot] + self->timeoutClient; // 0x0040743d..44
    return (deadline < now) ? 0 : 1;                                 // 0x00407447..4b
}
RE_REPLACE_SIG(0x00407430, CNetKeepAliveTimer_IsPeerAlive, "src/game/net_opcodes.cpp", "568bf1ff15");

// 0x00407450: __attribute__((thiscall))(timer *ECX, CNetSession *transport [ESP+0x14],
// const uint32_t *pFromDpid [ESP+0x18], two unused stack args), RET 0x10 (0x00407496/4ad/c3).
// Finds the player entry whose dpid == *pFromDpid under the transport CS (+0x34),
// then stamps lastHostTime (slot 0, the +0x20 quirk) or lastHeard[slot] with
// timeGetTime(). Returns 0 when no entry matched, else 1.
int __attribute__((thiscall)) CNetKeepAliveTimer_OnReceiveKeepAlivePing(
    CNetKeepAliveTimer *self, CNetSession *transport, const uint32_t *pFromDpid,
    int unused3, int unused4)
{
    (void)unused3;
    (void)unused4;

    CRITICAL_SECTION *cs = &transport->csLock;  // 0x0040745a LEA EBX,[EDI+0x34]
    EnterCriticalSection(cs);                   // 0x0040745e CALL [0x0060058c]

    int slot = -1;
    int count = transport->nMaxPlayers;         // 0x00407464 MOV ECX,[EDI+0x14]
    if (count > 0) {                            // 0x00407469 TEST / JLE 0x00407482
        uint32_t fromDpid = *pFromDpid;         // 0x0040746d..71
        const SNetPlayerTableEntry *p = transport->pPlayers; // 0x00407473 [EDI+0xc]
        for (int i = 0; i < count; i++) {       // 0x00407476..80 (stride ADD EAX,0x20)
            if (p[i].dpid == fromDpid) {
                slot = i;                       // match: JZ 0x004074c6 -> leave CS, JMP 0x0040748c
                break;
            }
        }
    }

    LeaveCriticalSection(cs);                   // 0x00407483 (no match) / 0x004074c7 (match)

    if (slot < 0)                               // 0x0040748c TEST / 0x0040748e JGE
        return 0;                               // 0x00407490 XOR EAX
    uint32_t now = imp_timeGetTime();           // 0x0040749b (slot 0) / 0x004074b0 (other)
    if (slot == 0)                              // 0x00407499 JNZ
        self->lastHostTime = now;               // 0x004074a1 (quirk: NOT lastHeard[0])
    else
        self->lastHeard[slot] = now;            // 0x004074b6 MOV [EBP+ESI*4+0x24],EAX
    return 1;                                   // 0x004074a4 / 0x004074bd MOV EAX,1
}
RE_REPLACE_SIG(0x00407450, CNetKeepAliveTimer_OnReceiveKeepAlivePing, "src/game/net_opcodes.cpp", "535556578b");

// 0x00407520: __cdecl, RET 0 (0x0040761e). Builds the logical->wire opcode map.
// 1) size gate 0x00573d38 = 0x100, malloc the table (0x00407525..3c).
// 2) qsort the 4-byte reserved-opcode array 0x005413f0[g_NetReservedOpcodeCount] by
//    byte 0 via 0x00407620 (0x00407541..53).
// 3) drop duplicate reserved opcodes: while adjacent byte-0s are equal, memmove the
//    tail down 4 bytes and decrement the count (0x00407558..0x004075b3; the
//    (count-i-1)*4 length is the SHL 0x1e/SUB/SHL 2 wrap at 0x00407583..8a).
// 4) map[logical] = the next wire byte >= logical that is not reserved (0x004075b5..
//    0x00407611; dl is a BYTE, the scan ends when dl wraps to 0 or map is full);
//    finally the gate global holds the filled entry count (0x00407615).
void __cdecl NetOpcodeTable_Initialize(void)
{
    g_bNetOpcodeTableInit_573d38 = 0x100;                  // 0x0040752a
    g_abyWireOpcodeTable_573d3c = (uint8_t *)CRT_malloc(0x100);    // 0x00407525..3c

    CRT_qsort(g_pNetReservedOpcodes, (size_t)g_NetReservedOpcodeCount, 4,
              NetOpcode_CompareFirstByte);                // 0x00407541..53

    int32_t count = g_NetReservedOpcodeCount;             // 0x00407558
    int32_t i = 0;                                        // 0x00407560 XOR ESI
    if (count - 1 > 0) {                                  // 0x00407562..67
        uint8_t *p = g_pNetReservedOpcodes;               // 0x0040756b
        while (i < count - 1) {                           // 0x00407569 / 0x004075b1
            while (p[0] == p[4]) {                        // 0x00407572..7c
                CRT_memmove(p, p + 4, (size_t)((count - i - 1) * 4)); // 0x0040757d..90
                count = g_NetReservedOpcodeCount - 1;     // 0x00407595..9e (global--)
                g_NetReservedOpcodeCount = count;
                if (!(i < count - 1))                     // 0x004075a3..a8
                    break;
            }
            i++;                                          // 0x004075aa
            p += 4;                                       // 0x004075ae
        }
    }

    uint8_t dl = 0;                                       // 0x004075bb XOR DL
    uint32_t out = 0;                                     // 0x004075bd XOR EBX
    int32_t ti = 0;                                       // 0x004075c3 XOR ECX
    uint32_t size = g_bNetOpcodeTableInit_573d38;          // 0x004075b5 MOV EDI,[0x00573d38]
    for (;;) {
        if (ti < count) {                                 // 0x004075cc CMP / JGE 0x004075f7
            uint8_t *e = g_pNetReservedOpcodes + ti * 4;  // 0x004075d0
            while (dl < size && dl == *e) {               // 0x004075d7..e7
                dl++;                                     // 0x004075e9
                ti++;                                     // 0x004075eb
                e += 4;                                   // 0x004075ec
                if (ti >= count)                          // 0x004075ef / JL 0x004075d7
                    break;
            }
        }
        out++;                                            // 0x004075fc
        g_abyWireOpcodeTable_573d3c[out - 1] = dl;                 // 0x004075fd MOV [EBX+EAX-1],DL
        dl++;                                             // 0x00407601 INC DL
        if (dl == 0)                                      // 0x00407607 JZ (byte wrap)
            break;
        size = g_bNetOpcodeTableInit_573d38;               // 0x00407609
        if (out >= size)                                  // 0x0040760f / JL 0x004075c7
            break;
        count = g_NetReservedOpcodeCount;                 // 0x004075c7 reload
    }
    g_bNetOpcodeTableInit_573d38 = out;                    // 0x00407615
}
RE_REPLACE_SIG(0x00407520, NetOpcodeTable_Initialize, "src/game/net_opcodes.cpp", "5153555657");

// lazy gate + wire byte for a logical opcode: the caller pattern seen at
// 0x00408741..58/5d/68 (13), 0x004081e2..ff (1E), 0x004084c4..e8 (0E).
static inline uint8_t WireOpcode(int logical)
{
    if (g_bNetOpcodeTableInit_573d38 == 0)
        NetOpcodeTable_Initialize();
    return g_abyWireOpcodeTable_573d3c[logical];
}

// ---------------------------------------------------------------------------
// 0x004077e0: __attribute__((thiscall))(dispatcher *ECX), RET 0 (0x0040844c region:
// 0x00407849..4c). Ctor: DynArray header (0x18) + data buffer (0x180 = 32 * 12 bytes),
// fields {count 0, elemSize 0xc, capacity 0x20, growBy 8, zeroNew 0}; data alloc failure
// frees the header and stores NULL. Returns self in EAX (0x00407847 MOV EAX,EDI).
// CNetPacketDispatcher: mpsetup.h (one definition, work log 11.54).
// ---------------------------------------------------------------------------

CNetPacketDispatcher *__attribute__((thiscall)) CNetPacketDispatcher_Ctor(CNetPacketDispatcher *self)
{
    CDynArray *arr = (CDynArray *)CRT_malloc(0x18);       // 0x004077e5..f3
    if (arr != NULL) {
        uint8_t *data = (uint8_t *)CRT_malloc(0x180);     // 0x004077fb..08
        arr->pData = (void *)data;                        // 0x0040780a MOV [ESI],EAX
        if (data == NULL) {
            Mem_Free(arr);                              // 0x0040780e..14 PUSH ESI/CALL 0x00523220
            arr = NULL;                                   // 0x00407817 XOR ESI,ESI
        } else {
            arr->nCount    = 0;                           // 0x0040781b
            arr->nElemSize = 0xc;                         // 0x0040781e
            arr->nCapacity = 0x20;                        // 0x00407825
            arr->nGrowBy   = 8;                           // 0x0040782c
            arr->bZeroInit = 0;                           // 0x00407833
        }
    }

    self->pArray = arr;                                   // 0x00407836 MOV [EDI],ESI
    self->pSortedTable = NULL;                            // +0x04..+0x14 zeroed 0x00407838..44
    self->nSortedCount = 0;
    self->bNeedsRebuild = 0;
    self->bHasPreSendHooks = 0;
    self->bHasPostSendHooks = 0;
    return self;                                          // 0x00407847 MOV EAX,EDI
}
RE_REPLACE_SIG(0x004077e0, CNetPacketDispatcher_Ctor, "src/game/net_opcodes.cpp", "5356578bf9");

// ---------------------------------------------------------------------------
// senders (all three verified instruction-by-instruction THIS session)
// ---------------------------------------------------------------------------

// 0x004081d0: __attribute__((fastcall))(CNetSession *ECX, const uint8_t *data EDX),
// RET 0 (0x00408219). Sends the coalesced-pairs buffer: length (data[8]&0x7f)*2+9
// (0x004081d8..de LEA EBX,[EAX+EAX+9]), wire op for logical 0x1e, mask = COPY of
// g_5745b8 (0x004081f6 MOV EAX,[0x005745b8]; stack copy at 0x00408202),
// reliable=1, extra=0. EAX = 0x00414650's result passes through (net_sync.cpp:165
// already declares this fastcall/int - the void in the P116c prep was wrong).
int __attribute__((fastcall)) NetSend_CoalescedPairs_1E(CNetSession *transport, const uint8_t *data)
{
    int len = (data[8] & 0x7f) * 2 + 9;                   // 0x004081d8..de
    uint8_t op = WireOpcode(0x1e);                        // 0x004081e2..ff MOV DL,[ECX+0x1e]
    uint32_t mask = g_5745b8;                  // 0x004081f6
    return CNetTransport_SendPacketByPeerMask(transport, &mask, op, data, (uint32_t)len, 1, 0); // 0x00408210
}
RE_REPLACE_SIG(0x004081d0, NetSend_CoalescedPairs_1E, "src/game/net_opcodes.cpp", "5153568bf2");

// 0x00408430 impl. ECX=transport (EDI), EDX=&peerMask (EBP), info = stack arg:
// - gate nLocalPlayerSlot (+0x30) < 0 && dpidLocalPlayer (+0x2c) != 0 (0x0040843b..47):
//   CS-lock (+0x34, 0x0040844c CALL [0x0060058c]), scan pPlayers stride 0x20
//   (0x00408453..70) for the entry whose dpid == dpidLocalPlayer, unlock,
//   store the found index (-1) into nLocalPlayerSlot (0x0040847e); for slot >= 0
//   AND the three slot-mask globals with g_PeerSlotClearMask_5423b8[slot] (0x00408483..ae).
// - 9-byte payload {nLocalPlayerSlot byte, info[0] dword at buf+1 (UNALIGNED,
//   0x004084c1/c9), info byte +8 dword at buf+5 (0x004084c3/cf)}; wire op for 0x0e;
//   send with the CALLER's mask pointer (PUSH EBP at 0x004084ef), reliable=0, extra=0.
// - EAX = 0x00414650's result passes through; ADD ESP,0xC + RET 0x4 at 0x004084fb..fe.
extern "C" __attribute__((used)) int NetSend_LocalSlotInfo_0E_impl(
    CNetSession *transport, const uint32_t *pPeerMask, const uint32_t *info)
{
    if (transport->nLocalPlayerSlot < 0 && transport->dpidLocalPlayer != 0) { // 0x0040843b..47
        CRITICAL_SECTION *cs = &transport->csLock;        // 0x00408449 LEA EBX,[EDI+0x34]
        EnterCriticalSection(cs);                         // 0x0040844d CALL [0x0060058c]
        int slot = -1;
        const SNetPlayerTableEntry *p = transport->pPlayers; // 0x0040845f [EDI+0xc]
        int count = transport->nMaxPlayers;               // 0x00408453 MOV ECX,[EDI+0x14]
        for (int i = 0; i < count; i++) {                 // 0x00408458..70
            if (p[i].dpid == transport->dpidLocalPlayer) {
                slot = i;                                 // match: JZ 0x00408501 -> unlock, JMP
                break;
            }
        }
        LeaveCriticalSection(cs);                         // 0x00408473 / 0x00408502 CALL [0x00600618]
        transport->nLocalPlayerSlot = slot;               // 0x0040847e MOV [EDI+0x30],ESI
        if (slot >= 0) {                                  // 0x00408481 JL 0x004084b4
            uint32_t keep = g_PeerSlotClearMask_5423b8[slot];    // 0x00408483
            g_5745b4 &= keep;                  // 0x0040848a..a2
            g_5745b8 &= keep;                  // 0x00408490..a8
            g_5745bc &= keep;                  // 0x00408496..ae
        }
    }

    uint8_t buf[12];                                      // payload at [ESP+0x10] (0x004084b7)
    buf[0] = (uint8_t)transport->nLocalPlayerSlot;        // 0x004084b4..b7
    memcpy(buf + 1, &info[0], 4);                         // 0x004084bf..c9 (unaligned +1)
    memcpy(buf + 5, (const uint8_t *)info + 8, 4);        // 0x004084c1..cf (unaligned +5)
    uint8_t op = WireOpcode(0x0e);                        // 0x004084c4..e8 MOV DL,[ECX+0xe]
    return CNetTransport_SendPacketByPeerMask(transport, pPeerMask, op, buf, 9, 0, 0); // 0x004084f2
}

// fastcall ECX/EDX + ONE stack arg with CALLEE pop: not expressible as a C prototype
// (net_sync.cpp:3187 / explore.cpp:1686 / stats.cpp:1224 naked pattern).
extern "C" __attribute__((naked)) void NetSend_LocalSlotInfo_0E(void)
{
    // entry stack: [ESP]=ret, [ESP+4]=info; ECX=transport, EDX=&peerMask
    __asm__ volatile(
        "pushl 4(%esp)\n\t"          // info
        "pushl %edx\n\t"            // &peerMask   (0x00408439 MOV EBP,EDX)
        "pushl %ecx\n\t"            // transport   (0x00408437 MOV EDI,ECX)
        "call _NetSend_LocalSlotInfo_0E_impl\n\t"
        "addl $0xc,%esp\n\t"
        "ret $4\n\t");              // 0x004084fb ADD ESP,0xC; 0x004084fe RET 0x4
}
RE_REPLACE_SIG(0x00408430, NetSend_LocalSlotInfo_0E, "src/game/net_opcodes.cpp", "83ec0c5355");

// 0x00408740: __attribute__((fastcall))(CNetSession *ECX, const uint32_t *data EDX),
// RET 0 (0x0040878b). Owner mask: (data[0] >> (uint8 shift at transport+0x50, SHR ESI,CL
// at 0x0040874f..52 - x86 masks the count, net_sync.cpp:1819 idiom)) << 4 into the
// 16-byte slots of g_pPeerMaskSlots_5422c0 (0x00408765..6d). Wire op for logical 0x13,
// fixed length 0x1d, reliable=1, extra=0; EAX = 0x00414650's result passes through.
int __attribute__((fastcall)) NetSend_PeerOpcode_13(CNetSession *transport, const uint32_t *data)
{
    uint32_t shift = *(const uint32_t *)((const uint8_t *)transport + 0x50); // 0x0040874f
    uint32_t ownerIdx = data[0] >> (shift & 0x1f);                           // 0x0040874d..52
    uint8_t op = WireOpcode(0x13);                                           // 0x0040875d..68
    uint32_t mask = g_pPeerMaskSlots_5422c0[ownerIdx << 2];                  // 0x00408765..6d (<<4 bytes)
    return CNetTransport_SendPacketByPeerMask(transport, &mask, op, data, 0x1d, 1, 0); // 0x00408782
}
RE_REPLACE_SIG(0x00408740, NetSend_PeerOpcode_13, "src/game/net_opcodes.cpp", "51a1383d57");

// ---------------------------------------------------------------------------
// I65 chunk 2 (P116d/P116e/P116f): chat + energy/impulse senders+receivers
// and the file-transfer dtor. Each NOT-self-testable function below was read
// IN FULL against the Ghidra disassembly of its body THIS session (2026-11-04).
// ---------------------------------------------------------------------------
#define CRT_strncpy crt_strncpy  // M124i bridge (was RE_FUNC at 0x00528220)  // // CALL at 0x004089eb, ADD ESP,0xc at 0x004089f9
#define ChatFormatAndDisplay RE_FUNC(int (__thiscall *)(void *, int, int, const char *), 0x00403f70) // rebuilt in net_sync.cpp:3012; call via VA reaches the hook

// 0x00408960: __attribute__((thiscall))(unused ECX, CNetSession *transport [ESP+4],
// const uint32_t *pFromDpid [ESP+8], two unused args, const char *data [ESP+0x14]),
// RET 0x14 (0x004089b4). Chat receive: find the player whose dpid == *pFromDpid under
// the transport CS (+0x34), then chatMgr->FormatAndDisplayChat(slot, (int)(signed
// char)data[0], data+1). Slot -1 when no match (OR ESI,-1 at 0x00408996); the match
// path unlocks at 0x004089b8 and JMPs 0x00408999 with ESI = index. EAX = the 0x00403f70
// result passes through (POPs at 0x004089b1..b3 do not touch EAX).
int __attribute__((thiscall)) NetRecv_ChatPacket_09(void *self, CNetSession *transport,
    const uint32_t *pFromDpid, int unused3, int unused4, const char *data)
{
    (void)self;
    (void)unused3;
    (void)unused4;

    CRITICAL_SECTION *cs = &transport->csLock;            // 0x00408967 LEA EBX,[EDI+0x34]
    EnterCriticalSection(cs);                            // 0x0040896b CALL [0x0060058c]
    int slot = -1;
    int count = transport->nMaxPlayers;                  // 0x00408971 MOV ECX,[EDI+0x14]
    if (count > 0) {                                     // 0x00408976 TEST / 0x00408978 JLE
        uint32_t fromDpid = *pFromDpid;                  // 0x0040897a..7e
        const SNetPlayerTableEntry *p = transport->pPlayers; // 0x00408980 [EDI+0xc]
        for (int i = 0; i < count; i++) {                // 0x00408987..8d (ADD EAX,0x20)
            if (p[i].dpid == fromDpid) {                 // 0x00408983 CMP / 0x00408985 JZ
                slot = i;                                // match: JMP 0x004089b7
                break;
            }
        }
    }
    LeaveCriticalSection(cs);                            // 0x00408990 no-match / 0x004089b8 match

    return ChatFormatAndDisplay(g_pModal573bbc, slot,
                                (int)(signed char)data[0],  // 0x0040899d MOVSX EDX,byte[EAX]
                                data + 1);                  // 0x004089a0 LEA ECX,[EAX+1]
}                                                       // CALL 0x004089ac, RET 0x14 0x004089b4
RE_REPLACE_SIG(0x00408960, NetRecv_ChatPacket_09, "src/game/net_opcodes.cpp", "5356578b7c");

// 0x004089c0: __attribute__((fastcall))(CNetSession *ECX, const uint32_t *mask EDX,
// uint32_t mode [ESP+4] (low byte), char *text [ESP+8]), RET 0x8 (0x00408a40).
// Payload = {mode byte, strncpy(text, 0xa0) copy}; strlen of the copy via repne scasb
// (0x004089f0..0x00408a00), then the ORIGINAL writes text[0x9f] = 0 (0x00408a01 -
// NUL-terminates the caller's 0xa0+1-byte buffer, NOT the copy; no Config gate - the
// audit removed the invented one). Wire op for logical 0x09 (0x00408a08..28),
// len = strlen+2 (0x00408a0d..0f), reliable=1, extra=0. EAX = 0x00414650's result
// passes through (POPs/ADD ESP,0xa4 at 0x00408a36..3a leave EAX alone).
int __attribute__((fastcall)) NetSend_ChatPacket_09(CNetSession *transport,
    const uint32_t *pPeerMask, uint32_t mode, char *text)
{
    uint8_t buf[0xa4];                                   // SUB ESP,0xa4 at 0x004089c0
    buf[0] = (uint8_t)mode;                              // 0x004089c6 MOV AL,[ESP+0xa8] (slot E+0x4, arg1) /
                                                         // 0x004089e7 MOV [ESP+0x1c],AL (slot E-0xa4)
    CRT_strncpy((char *)buf + 1, text, 0xa0);            // 0x004089da..eb CALL 0x00528220
    int len = (int)strlen((const char *)buf + 1);        // 0x004089f0..0x00408a00 LEA/SCASB/NOT/DEC
    text[0x9f] = 0;                                      // 0x00408a01 MOV byte [ESI+0x9f],0
    uint8_t op = WireOpcode(0x09);                       // 0x00408a08..28 MOV CL,[map+9]
    return CNetTransport_SendPacketByPeerMask(transport, pPeerMask, op, buf,
                                              (uint32_t)len + 2, 1, 0); // 0x00408a0d..0f / 0x00408a31
}
RE_REPLACE_SIG(0x004089c0, NetSend_ChatPacket_09, "src/game/net_opcodes.cpp", "81eca40000");

// 0x00409070: __attribute__((fastcall))(CNetSession *ECX, const uint32_t *data EDX),
// RET 0 (0x004090c8). Sends data[0x19]*4+0x1a bytes (0x0040907b/83 LEA EBP,[EAX*4+0x1a]),
// wire op for logical 0x10 (0x0040908a..a5 MOV AL,[map+0x10]), owner mask = COPY on the
// stack of g_pPeerMaskSlots_5422c0[(data[0] >> shift) << 4], shift dword at
// transport+0x50 with SHR ESI,CL (0x00409080/8f/a2/aa, store 0x004090b1, &local 0x004090b6),
// reliable=1, extra=0. EAX = 0x00414650's result passes through -> hook returns int
// (prep's void wrong, same lesson as NetSend_PeerOpcode_13).
int __attribute__((fastcall)) NetSend_ActiveSubObjects_10(CNetSession *transport, const uint32_t *data)
{
    int len = ((const uint8_t *)data)[0x19] * 4 + 0x1a;  // 0x0040907b MOV AL,[EDI+0x19] / 0x00409083
    uint32_t shift = *(const uint32_t *)((const uint8_t *)transport + 0x50); // 0x00409080
    uint32_t ownerIdx = data[0] >> (shift & 0x1f);       // 0x0040907e MOV ESI,[EDI] / 0x0040908f SHR ESI,CL
    uint8_t op = WireOpcode(0x10);                       // 0x0040908a..a5 MOV AL,[map+0x10]
    uint32_t mask = g_pPeerMaskSlots_5422c0[ownerIdx << 2]; // 0x004090a2 SHL ESI,4 / 0x004090aa
    return CNetTransport_SendPacketByPeerMask(transport, &mask, op, data,
                                              (uint32_t)len, 1, 0); // 0x004090b1..be CALL 0x00414650
}
RE_REPLACE_SIG(0x00409070, NetSend_ActiveSubObjects_10, "src/game/net_opcodes.cpp", "5153555657");

// ---------------------------------------------------------------------------
// 0x00409100: __attribute__((thiscall))(unused ECX, 4 unused stack args,
// const uint8_t *pkt [ESP+0x14]), RET 0x14 (0x0040914a/0x00409262).
// NET RECEIPT checked IN FULL against the Ghidra disassembly THIS session - the
// P116e prep was WRONG about the lookup: there is no g_EntityMgr; the hash lives
// INSIDE the net facade: CHashTable at (g_pNetSession[0x00574644] + 0x44)
// (0x0040910b/14 + CALL 0x00403c00 at 0x0040911a; net_sync.cpp:2531 idiom), and the
// looked-up object is a CFortress (component.h: componentCount 0x3d8c,
// components3d90 0x3d90, field178 0x178, comp def 0x54c / energy 0x558).
// pkt = {entityId dword, amount float, targetId dword} (0x00409109, +0x004091a0
// FDIVR [EDX+4], 0x00409209).
// ---------------------------------------------------------------------------
#define CHashTable_GetBucketIndex \
    RE_FUNC(uint32_t (__attribute__((thiscall)) *)(CHashTable *, uint32_t), 0x00403c00) // entities.cpp:1057 idiom; RET 4 (no ADD ESP at 0x0040911f)
#define CFortress_RaiseAlertTimerByIndex \
    RE_FUNC(void (__attribute__((thiscall)) *)(CFortress *, int), 0x0043cbb0) // digest:2454 name; PUSH 0 / MOV ECX,ESI / CALL at 0x004091f6..00

int __attribute__((thiscall)) NetRecv_EnergyTransfer_11(void *self, void *transport,
    const uint32_t *pFromDpid, int unused3, int unused4, const uint8_t *pkt)
{
    (void)self; (void)transport; (void)pFromDpid; (void)unused3; (void)unused4;

    uint32_t entityId = *(const uint32_t *)(pkt + 0);   // 0x00409109 MOV EDI,[EAX]
    CFortress *fort = NULL;
    if (entityId != 0) {                               // 0x00409110 TEST EDI,EDI / JZ
        CHashTable *tab = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44); // 0x0040910b/14
        uint32_t b = CHashTable_GetBucketIndex(tab, entityId); // 0x00409117..1a
        SHashNode *n = tab->ppBuckets[b];              // 0x0040911f..22
        while (n != NULL && n->key != entityId)        // 0x00409129..32 (CMP [EAX],EDI / next)
            n = n->pNext;
        if (n != NULL)                                 // 0x00409134..36
            fort = (CFortress *)n->value;              // 0x00409138 MOV ESI,[EAX+4]
    }
    if (fort == NULL)                                  // 0x0040913f/41
        return 0;                                      // 0x00409143 XOR EAX, RET 0x14

    // count type-6 component defs (type = WORD at def+0x48; screens.cpp:949 idiom)
    int count = fort->componentCount;                  // 0x0040914d MOV EDX,[ESI+0x3d8c]
    int n6 = 0;                                        // EBX (0x00409155)
    for (int i = 0; i < count; i++) {                  // 0x0040915c/162 + 0x00409166..87
        CFortressComponent *c = fort->components3d90[i]; // 0x0040916a/70 [ESI+0x3d90][i]
        if (*(const int16_t *)((const uint8_t *)c->def + 0x48) == 6) // 0x00409177 MOV ECX,[ECX+0x54c] / 0x0040917d CMP word,BP(6)
            n6++;                                      // 0x00409183 INC EBX
    }

    if (n6 != 0) {                                     // 0x0040918d TEST EBX / JZ 0x004091eb
        // M140i-8: volatile = the m32 round trip. x87expr:
        //   004091a3 slot[E-0x4] = ([EDX + 0x4]:float / int(slot[E-0x4]));   (FSTP, share rounded)
        //   004091da [EAX + 0x558]:float = ([EAX + 0x558]:float - (slot[E-0x4] * g_00577928:float));
        // the FLD at 0x004091cb re-reads the ROUNDED share on every iteration.
        volatile float share = *(const float *)(pkt + 4) / (float)n6; // 0x00409191 FILD n6 / 0x004091a0 FDIVR [EDX+4] / FSTP 0x004091a3
        for (int i = 0; i < fort->componentCount; i++) {   // 0x00409195 TEST count + 0x004091a7 JLE skip;
            CFortressComponent *c = fort->components3d90[i]; // guard re-reads 0x3d8c 0x004091a9
            if (*(const int16_t *)((const uint8_t *)c->def + 0x48) == 6) // 0x004091be/1c4
                c->energy = c->energy - share * g_NetEnergyScale_577928; // 0x004091ca..da FLD/FMUL/FSUBR [EAX+0x558]/FSTP
        }
    }

    // UNCONDITIONAL (also when n6 == 0): energy timer stamp + alert call
    fort->field178[0] = (uint32_t)x87_ftol((long double)g_NetEnergyTimerInit_57792c); // 0x004091eb FLD / 0x004091f1 CALL 0x005283d0 trunc / 0x004091fa MOV [ESI+0x178],EAX
    CFortress_RaiseAlertTimerByIndex(fort, 0);         // 0x004091f6..0x00409200

    uint32_t targetId = *(const uint32_t *)(pkt + 8);  // 0x00409205..09 (global/pkt RE-READ at 0x00409210)
    if (targetId != 0) {                               // 0x0040920c TEST ECX / JZ 0x00409248
        CHashTable *tab2 = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44); // inline GetBucketIndex 0x00409216..27 (mask & else DIV modulo)
        uint32_t b2 = CHashTable_GetBucketIndex(tab2, targetId);
        SHashNode *n2 = tab2->ppBuckets[b2];           // 0x0040922a/2d
        while (n2 != NULL && n2->key != targetId)      // 0x00409234..3d
            n2 = n2->pNext;
        // F5/A984c (asm read this session): the asm probes the NODE at 0x0040923f
        // (TEST/JZ), loads n2->value at 0x00409243 (MOV EAX,[EAX+4]) and probes THAT
        // value pointer at 0x0040924a (TEST/JZ 0x00409258) before the store - the
        // absent-node path (0x00409248 XOR EAX,EAX) merges into the same second test.
        if (n2 != NULL && n2->value != NULL) {         // 0x0040923f..4c two probes
            *(uint32_t *)((uint8_t *)n2->value + 0x1c0) = 1; // 0x0040924e MOV [EAX+0x1c0],1 (net-dirty stamp, CFortress; unnamed at 0x1c0)
        }
    }
    return 1;                                          // 0x0040925b MOV EAX,1
}
RE_REPLACE_SIG(0x00409100, NetRecv_EnergyTransfer_11, "src/game/net_opcodes.cpp", "518b442418");

// 0x00409270: __attribute__((fastcall))(CNetSession *ECX, const uint32_t *data EDX),
// RET 0 (0x004092bb). Same shape as NetSend_PeerOpcode_13 but fixed length 0xc and
// wire op for logical 0x11 (0x00409298 MOV DL,[map+0x11]); owner mask from
// (data[0] >> [transport+0x50]) << 4 into g_pPeerMaskSlots_5422c0, COPIED to the
// stack (store 0x004092a5, &local 0x004092aa); reliable=1, extra=0; EAX passes
// through -> int.
int __attribute__((fastcall)) NetSend_EnergyTransfer_11(CNetSession *transport, const uint32_t *data)
{
    uint32_t shift = *(const uint32_t *)((const uint8_t *)transport + 0x50); // 0x0040927f
    uint32_t ownerIdx = data[0] >> (shift & 0x1f);     // 0x0040927d MOV ESI,[EDI] / 0x00409282 SHR ESI,CL
    uint8_t op = WireOpcode(0x11);                     // 0x00409271..98 gate + MOV DL,[map+0x11]
    uint32_t mask = g_pPeerMaskSlots_5422c0[ownerIdx << 2]; // 0x00409295 SHL ESI,4 / 0x0040929d
    return CNetTransport_SendPacketByPeerMask(transport, &mask, op, data, 0xc, 1, 0); // 0x004092a3 PUSH 0xc / 0x004092b2
}
RE_REPLACE_SIG(0x00409270, NetSend_EnergyTransfer_11, "src/game/net_opcodes.cpp", "51a1383d57");

// 0x004092f0: __attribute__((thiscall))(unused ECX, 4 unused stack args,
// const uint8_t *pkt [ESP+0x14]), RET 0x14 (0x0040933e/0x00409395). SAME inline
// facade-hash lookup (0x004092fc..13 uses mask/AND else DIV - CHashTable_GetBucketIndex
// semantics, entities.cpp:1057 callee form). pkt = {entityId, dx float, dy float}
// (0x004092f6, FLD [EBX+4]/[EBX+8]). CFortress fields: timer int32 at +0x16c
// (field16c), float accumulators at +0x190/+0x194 (field190/field194; projectile.cpp:2281
// documents the same +0x16c/+0x190/+0x194 fort impulse triple). Timer init value =
// trunc of float [0x005ae4f0] via CALL 0x005283d0 (0x0040935f..65), stamped BEFORE
// the two FADDs. Self-tested (st_net_opcodes.cpp).

int __attribute__((thiscall)) NetRecv_VelocityImpulse_12(void *self, void *transport,
    const uint32_t *pFromDpid, int unused3, int unused4, const uint8_t *pkt)
{
    (void)self; (void)transport; (void)pFromDpid; (void)unused3; (void)unused4;

    uint32_t entityId = *(const uint32_t *)(pkt + 0);   // 0x004092f6 MOV ECX,[EBX]
    CFortress *fort = NULL;
    if (entityId != 0) {                               // 0x004092f8 TEST / JZ 0x00409334
        CHashTable *tab = (CHashTable *)((uint8_t *)g_NetSession_574644 + 0x44); // 0x004092fc..9313 inline
        uint32_t b = CHashTable_GetBucketIndex(tab, entityId);
        SHashNode *n = tab->ppBuckets[b];              // 0x00409316/19
        while (n != NULL && n->key != entityId)        // 0x00409320..29
            n = n->pNext;
        if (n != NULL)                                 // 0x0040932b/2d
            fort = (CFortress *)n->value;              // 0x0040932f MOV ESI,[EAX+4]
    }
    if (fort == NULL)                                  // 0x00409336/38
        return 0;                                      // 0x0040933a XOR EAX, RET 0x14

    uint8_t *f = (uint8_t *)fort;
    if (*(int32_t *)(f + 0x16c) == 0) {                // 0x00409341 MOV EAX,[ESI+0x16c] / TEST / JNZ
        *(float *)(f + 0x190) = 0.0f;                  // 0x0040934b
        *(float *)(f + 0x194) = 0.0f;                  // 0x00409355
    }
    *(int32_t *)(f + 0x16c) = x87_ftol((long double)g_NetImpulseTimerInit_5ae4f0); // 0x0040935f FLD / 0x00409365 CALL 0x005283d0 trunc / 0x0040936a store
    *(float *)(f + 0x190) = *(const float *)(pkt + 4) + *(float *)(f + 0x190); // 0x00409375 FLD [EBX+4] / FADD [ESI+0x190] / FSTP
    *(float *)(f + 0x194) = *(const float *)(pkt + 8) + *(float *)(f + 0x194); // 0x00409384..8d
    return 1;                                          // 0x00409370 MOV EAX,1
}
RE_REPLACE_SIG(0x004092f0, NetRecv_VelocityImpulse_12, "src/game/net_opcodes.cpp", "538b5c2418");

// 0x004093a0: __attribute__((fastcall))(CNetSession *ECX, const uint32_t *data EDX),
// RET 0 (0x004093eb). Byte-for-byte the NetSend_EnergyTransfer_11 shape with wire op
// for logical 0x12 (0x004093c8 MOV DL,[map+0x12]); len 0xc, reliable=1, extra=0,
// mask stack copy (store 0x004093d5, &local 0x004093da); EAX passes through -> int.
int __attribute__((fastcall)) NetSend_VelocityImpulse_12(CNetSession *transport, const uint32_t *data)
{
    uint32_t shift = *(const uint32_t *)((const uint8_t *)transport + 0x50); // 0x004093af
    uint32_t ownerIdx = data[0] >> (shift & 0x1f);     // 0x004093ad MOV ESI,[EDI] / 0x004093b2 SHR ESI,CL
    uint8_t op = WireOpcode(0x12);                     // 0x004093a1..c8 gate + MOV DL,[map+0x12]
    uint32_t mask = g_pPeerMaskSlots_5422c0[ownerIdx << 2]; // 0x004093c5 SHL ESI,4 / 0x004093cd
    return CNetTransport_SendPacketByPeerMask(transport, &mask, op, data, 0xc, 1, 0); // 0x004093d3 PUSH 0xc / 0x004093e2
}
RE_REPLACE_SIG(0x004093a0, NetSend_VelocityImpulse_12, "src/game/net_opcodes.cpp", "51a1383d57");

// ---------------------------------------------------------------------------
// 0x00409650: __attribute__((thiscall))(CNetFileTransferManager *ECX,
// unsigned flags [ESP+4] (low byte at 0x00409679 MOV AL,[ESP+0xc] after 2 pushes)),
// RET 4 (0x00409694). Scalar deleting dtor, body read IN FULL against the Ghidra
// disassembly THIS session:
//   transfers dyn-array POINTER at +0x10 (0x00409654); its data buffer freed first
//   (0x00409661..68), then the header (0x00409670..71) - both via 0x00523220 cdecl
//   (repo canonical Mem_Free, not "Mem_Free"). Two vtable stamps: 0x0053b298
//   (derived, 0x00409657) BEFORE the frees, 0x0053b120 (base, 0x0040967d) after.
//   flags&1 -> free(self) (0x00409687). EAX = self (0x00409690 MOV EAX,ESI).
// NOT self-testable (heap frees). The remaining CNetFileTransferManager members
// belong to later I65 chunks; only the two touched offsets are named here.
// ---------------------------------------------------------------------------
struct CNetFileTransferManager {
    void      *vtbl;        // +0x00 0x0053b298 (derived) -> 0x0053b120 (base)
    uint32_t   unk_04;
    uint32_t   unk_08;
    uint32_t   unk_0c;
    CDynArray *transfers;   // +0x10 (0x00409654)
};
static_assert(sizeof(CNetFileTransferManager) == 0x14, "xfer mgr size");
static_assert(offsetof(CNetFileTransferManager, transfers) == 0x10, "transfers");

CNetFileTransferManager *__attribute__((thiscall)) CNetFileTransferManager_ScalarDeletingDtor(
        CNetFileTransferManager *self, unsigned int flags)
{
    CDynArray *arr = self->transfers;                    // 0x00409654 MOV EDI,[ESI+0x10]
    self->vtbl = g_p_53b298;                     // 0x00409657
    if (arr != NULL) {                                   // 0x0040965d TEST EDI / JZ 0x00409679
        if (arr->pData != NULL)                          // 0x00409661..65
            Mem_Free(arr->pData);                      // 0x00409667..6d PUSH/CALL 0x00523220/ADD ESP,4
        Mem_Free(arr);                                 // 0x00409670..76
    }
    self->vtbl = g_p_53b120;                     // 0x0040967d
    if ((uint8_t)flags & 1)                              // 0x00409679 byte read + 0x00409683 TEST AL,1
        Mem_Free(self);                                // 0x00409687..8d
    return self;                                         // 0x00409690 MOV EAX,ESI
}
RE_REPLACE_SIG(0x00409650, CNetFileTransferManager_ScalarDeletingDtor, "src/game/net_opcodes.cpp", "568bf1578b");

// ---------------------------------------------------------------------------
// I65 chunk 3 (P116g/P116h/P116i/P116j): the file-transfer subsystem of
// n_file.cpp - sequence counter, CDynArray_InsertAt, VFS read wrapper,
// reliable-send wrapper, SendFile and the three receive handlers (wire
// opcodes 0x32 header / 0x34 chunk / 0x35 completion).
// Each NOT-self-testable function below was read IN FULL against the asm of
// its body THIS session (2026-11-04) plus the dispatcher call sites
// 0x004097ef..00 (0x0040a3a0); every comment address is from that asm.
// 0x00409c40 and 0x00409c10 use the unrepresentable 2-register fastcall
// hybrid (ECX/EDX + stack args + RET n): extern "C" naked stubs, the
// 0x00408430 pattern above. They are NOT st.call-testable - the harness
// would double-pop the callee-cleaned stack args against the original
// bytes (P116h's "self-test yes" is wrong for that reason).
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// chunk-3 callees (conventions confirmed THIS session)
// ---------------------------------------------------------------------------
#define VFS_Open RE_FUNC(void *(__attribute__((thiscall)) *)(void *, const char *, const char *, const char *, int32_t), 0x004dbcf0) // H1: was VFS_Open; CALL 0x00409f9a/0x00409853, no ADD ESP -> callee pops RET 0x10
#define VFS_CloseFile RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80) // CALL 0x00409b04/0x0040a113, no ADD ESP -> RET 4
#define CVirtualFile_NotifyReadCallbacks RE_FUNC(void (__attribute__((fastcall)) *)(CVirtualFile *f, int32_t n), 0x004de290) // CALL 0x00409c2a (image_dispatch.cpp:48 idiom)
#define CVirtualFile_NotifyWriteCallbacks RE_FUNC(void (__attribute__((fastcall)) *)(CVirtualFile *f, int32_t n), 0x004de2c0) // CALL 0x0040a23f MOV ECX,EDI / MOV EDX,EBX, no ADD ESP (globals.h:1199)
#define CRT_realloc crt_realloc  // M124i bridge (was RE_FUNC at 0x005231c0)  // // 0x00409c8a / 0x0040a024, ADD ESP,8 at 0x00409c91/0x0040a02b
#define CRT_remove crt_unlink  // M124i bridge (was RE_FUNC at 0x00528780)  // // 0x0040a11d / 0x0040a313, ADD ESP,4 at 0x0040a122/0x0040a318
#define CNetPlayerTable_FindSlotByDPID RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pPlayerTable, const uint32_t *pFromDpid), 0x00406310) // ECX = transport+4 (0x00409ef2/9fa), dpid ptr passed unchanged (entities.cpp:363 form)
#define CNetPlayerTable_ResolveLocalPlayerSlot RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *pPlayerTable), 0x00404960) // rebuilt net_chat.cpp:234; bare RET, no stack args (0x00409886/89; the stack arg in the original site is the NextSeq out slot below it)
// 0x00404200 at 0x00409bc1 / 0x00409bd9 / 0x0040a0e9 is a COMDAT-folded empty ~SFileXferRecord() dtor (bare RET, no-op).
// 0x0040a660 is rebuilt in this file (chunk 4, P116k) - the prototype stays the
// same, so the SendFile call site below (0x0040997f shape: thiscall ECX=EBP=
// this; pushes (n, buf, &sum)) calls our function directly.
void __attribute__((thiscall)) NetFile_AccumulateByteChecksum(void *self, uint16_t *pSum,
                                                              const uint8_t *pData, int n);
// 0x0040a690 / 0x0040a6d0 are rebuilt in this file now (I122, M117 leftovers) -
// prototypes; the call sites below call the rebuilds directly and the
// RE_REPLACE_SIG patch routes every other caller through them as well.
int32_t __attribute__((thiscall)) CNetFileXfer_FindTransferIndexById(CNetFileTransferManager *self, uint32_t id); // RET 4 at 0x0040a6c6 (ONE stack arg; W11 s3: the caller's extra PUSH EAX=0 at 0x00409bac is a6d0's flag)
int32_t __attribute__((thiscall)) CNetFileXfer_CloseAndRemoveTransfer(CNetFileTransferManager *self, int32_t idx, int flag); // RET 8 at 0x0040a703/a7ab (PUSH EAX=idx at 0x00409bb5 + the 0 pushed at 0x00409bac = flag)

// ---------------------------------------------------------------------------
// transfer record (0x78) + packet layouts. Offsets pinned THIS session by
// the SendFile stores (destMask 0x00409882, id 0x0040989b, name 0x004098ae
// strncpy 0x3f, state -1 0x004098bd, size 0x004098f8, chunkSize 0x00409907,
// numChunks 0x00409916, checksum 0x004099ac, pendingAcks/pendingDone
// 0x00409abe/ac5, allOk 0x00409a73, cbCtx 0x00409ad3, callback 0x00409ae1)
// and the receive handlers' reads (file +0x48 at 0x0040a1e2/0040a22b,
// size +0x50 0x0040a20a, chunkSize +0x58 0x0040a1eb, numChunks +0x5c
// 0x0040a1f9, checksum +0x60 0x0040a277, runningChecksum +0x62 0x0040a222,
// name +0x08 via +0x08/+0x4f74, pendingDone +0x68 0x0040a490, allOk +0x6c
// 0x0040a472/0x0040a4a4, callback +0x70 0x0040a458, cbCtx +0x74 0x0040a46c).
// bytesSent +0x54 untouched in this chunk.
// ---------------------------------------------------------------------------
typedef void (__attribute__((fastcall)) *FileXferCallback)(void *ctx, const char *name, int slot, int status); // ECX=ctx EDX=name (CALL EAX at 0x0040a470: pushes (status, slot) + EDX=name + ECX=+0x74)

struct SFileXferRecord {
    uint32_t         dwPeerMask;     // +0x00
    uint32_t         id;             // +0x04 (search key: records scanned at data+4, stride 0x78 at 0x0040a19f..0x0040a1b0 / 0x0040a3cf..e0)
    char             name[0x40];     // +0x08
    CVirtualFile    *pFile;          // +0x48
    int32_t          state;          // +0x4c (-1 SendFile, 1 receive-opened, 2 send-OK - dead local store 0x0040a0dd)
    int32_t          nSize;          // +0x50
    int32_t          nBytesSent;     // +0x54
    int32_t          nChunkSize;     // +0x58
    uint16_t         nNumChunks;     // +0x5c
    uint16_t         nChunksDone;    // +0x5e (INC 0x0040a24c)
    uint16_t         wChecksum;      // +0x60
    uint16_t         wRunChecksum;   // +0x62
    int32_t          nPendingAcks;   // +0x64 (header acks; decremented inline at 0x00409704..92 - later chunk)
    int32_t          nPendingDone;   // +0x68
    int32_t          bAllOk;         // +0x6c
    FileXferCallback pCallback;      // +0x70
    void            *pCbCtx;         // +0x74
};
static_assert(sizeof(SFileXferRecord) == 0x78, "SFileXferRecord size");
static_assert(offsetof(SFileXferRecord, id) == 0x04, "id");
static_assert(offsetof(SFileXferRecord, name) == 0x08, "name");
static_assert(offsetof(SFileXferRecord, pFile) == 0x48, "pFile");
static_assert(offsetof(SFileXferRecord, state) == 0x4c, "state");
static_assert(offsetof(SFileXferRecord, nSize) == 0x50, "nSize");
static_assert(offsetof(SFileXferRecord, nChunkSize) == 0x58, "nChunkSize");
static_assert(offsetof(SFileXferRecord, nNumChunks) == 0x5c, "nNumChunks");
static_assert(offsetof(SFileXferRecord, nChunksDone) == 0x5e, "nChunksDone");
static_assert(offsetof(SFileXferRecord, wChecksum) == 0x60, "wChecksum");
static_assert(offsetof(SFileXferRecord, wRunChecksum) == 0x62, "wRunChecksum");
static_assert(offsetof(SFileXferRecord, nPendingDone) == 0x68, "nPendingDone");
static_assert(offsetof(SFileXferRecord, bAllOk) == 0x6c, "bAllOk");
static_assert(offsetof(SFileXferRecord, pCallback) == 0x70, "pCallback");
static_assert(offsetof(SFileXferRecord, pCbCtx) == 0x74, "pCbCtx");

// wire header packet, 0x4c (SendFile frame ESP+0x90..0xd7 at 0x00409b18..6f;
// receive reads id [EBP], name [EBP+4], size [EBP+0x44], chunk [EBP+0x48]
// WORD, checksum [EBP+0x4a] WORD at 0x00409f31..7f)
#pragma pack(push, 1)
struct SNetFileHeaderPkt {
    uint32_t id;             // +0x00
    char     name[0x40];     // +0x04
    uint32_t size;           // +0x44
    uint16_t chunkSize;      // +0x48
    uint16_t checksum;       // +0x4a
};
static_assert(sizeof(SNetFileHeaderPkt) == 0x4c, "SNetFileHeaderPkt size");
// completion/ack reply, 5 bytes (frame ESP+0x10..0x14 at 0x00409fb4..fe,
// len 0x5 pushed at 0x00409fcd; status byte +4 read at 0x0040a465/0x0040a47d)
struct SNetFileReplyPkt {
    uint32_t id;             // +0x00
    uint8_t  status;         // +0x04
};
static_assert(sizeof(SNetFileReplyPkt) == 5, "SNetFileReplyPkt size");
#pragma pack(pop)

// netId/sequence counter view: NextSeq (0x00409bf0) gets ECX = transport +
// 0x4c, i.e. the ADDRESS OF CNetSession::pNetIdCounters (mpsetup.h:116), and
// dereferences it (MOV EDX,[ECX] 0x00409bf4; LEA ECX,[EDI+0x4c] 0x0040988f).
struct CNetSeqCounter {
    uint32_t *counters;      // +0x00 == CNetSession::pNetIdCounters
};
static_assert(offsetof(CNetSeqCounter, counters) == 0x00, "counters");

// 0x00409bf0: __attribute__((thiscall))(CNetSeqCounter *ECX, int slot
// [ESP+0x04], uint32_t *pOut [ESP+0x08]), RET 0x8. Self-tested.
// *pOut = counters[slot]; counters[slot]++ (the SHL 2 / [EDX+EAX] at
// 0x00409bf6/bfe; RET 0x8 pops the out slot that the 0x00409881 PUSH left).
void __attribute__((thiscall)) CNetSequenceCounter_NextSeq(CNetSeqCounter *self, int slot, uint32_t *pOut)
{
    uint32_t *c = self->counters;   // 0x00409bf4 MOV EDX,[ECX]
    c = (uint32_t *)((uint8_t *)c + slot * 4); // 0x00409bf6 SHL EAX,2 / 0x00409bfe MOV EDX,[EDX+EAX]
    *pOut = *c;                     // 0x00409c01 MOV [ESI],EDX
    (*c)++;                         // 0x00409c08 INC
}
RE_REPLACE_SIG(0x00409bf0, CNetSequenceCounter_NextSeq, "src/game/net_opcodes.cpp", "8b4424048b");

// 0x00409c10: fastcall(ECX = pBuf, EDX = size) + stack (count [ESP+4],
// CVirtualFile *f [ESP+8]), RET 0x8 at 0x00409c33 - hybrid ABI, naked stub.
// r = f->Read(pBuf, size, count) (CALL [f->vtable+0x20] at 0x00409c21), then
// CVirtualFile_NotifyReadCallbacks(f, r) (CALL 0x004de290 at 0x00409c2a),
// EAX = r (0x00409c2f MOV EAX,EDI). NOT self-testable (ABI + live VFS).
extern "C" __attribute__((used)) uint32_t VFile_ReadWithProgressCallback_impl(
    void *pBuf, uint32_t size, uint32_t count, CVirtualFile *f)
{
    uint32_t r = f->vtable->Read(f, pBuf, size, count);
    CVirtualFile_NotifyReadCallbacks(f, r);
    return r;
}
extern "C" __attribute__((naked)) void VFile_ReadWithProgressCallback(void)
{
    // entry: ECX=pBuf, EDX=size, [ESP+4]=count, [ESP+8]=f; RET 0x8 pops both
    __asm__ volatile(
        "pushl 8(%esp)\n\t"          // f
        "pushl 8(%esp)\n\t"          // count
        "pushl %edx\n\t"            // size
        "pushl %ecx\n\t"            // pBuf
        "call _VFile_ReadWithProgressCallback_impl\n\t"
        "addl $0x10,%esp\n\t"
        "ret $8\n\t");
}
RE_REPLACE_SIG(0x00409c10, VFile_ReadWithProgressCallback, "src/game/net_opcodes.cpp", "568b74240c");

// 0x00409c40 impl (cdecl view of fastcall ECX=arr, EDX=elem, stack index;
// RET 0x4 pops the index at every exit 0x00409c56/9d/0x00409d16):
// NULL arr -> 0; index<0 or >count -> count (0x00409c5d..6b);
// count==capacity -> realloc(data, (cap+growBy)*elemSize) via 0x005231c0
// (0x00409c8a, NULL -> return 0), capacity += growBy, and if bZeroInit zero
// [newPtr + cap*elemSize, newPtr + (cap+growBy)*elemSize) with STOSD/STOSB
// (0x00409cb4..cc); then when index<count memmove the tail UP one slot via
// 0x00527ee0 (0x00409cdb..0x00409ced: EAX=count-index, IMUL elemSize);
// copy elemSize bytes from the saved elem ptr (REP MOVSD/MOVSB
// 0x00409cf0..03); count++ (0x00409d05..0b); EAX=1. NOT self-testable
// (hybrid ABI double-pop).
extern "C" __attribute__((used)) int CDynArray_InsertAt_impl(
    CDynArray *arr, const void *pElem, int index)
{
    if (arr == NULL)                // 0x00409c46 TEST EBX,EBX
        return 0;
    if (index < 0 || index > arr->nCount)  // 0x00409c5d..6b
        index = arr->nCount;
    if (arr->nCount == arr->nCapacity) {   // 0x00409c6d..72
        int es = arr->nElemSize;           // 0x00409c74
        int oldBytes = es * arr->nCapacity;        // 0x00409c7c IMUL EDI,EAX
        int newBytes = (arr->nCapacity + arr->nGrowBy) * es; // 0x00409c7f/81
        uint8_t *p = (uint8_t *)CRT_realloc(arr->pData, (size_t)newBytes); // 0x00409c8a
        if (p == NULL)                     // 0x00409c94..96
            return 0;
        arr->pData = p;                    // 0x00409ca8
        arr->nCapacity += arr->nGrowBy;    // 0x00409caa
        if (arr->bZeroInit)                // 0x00409cad..b2
            memset(p + oldBytes, 0, (size_t)(newBytes - oldBytes)); // 0x00409cb4..cc
    }
    int es = arr->nElemSize;               // 0x00409cca
    uint8_t *dst = (uint8_t *)arr->pData + (size_t)index * es; // 0x00409ccd..d4
    int tail = arr->nCount - index;        // 0x00409cd6..d9
    if (tail > 0)                          // 0x00409cdb JLE
        CRT_memmove(dst + es, dst, (size_t)tail * es); // 0x00409ce8 (repo CRT_memmove macro = 0x00527ee0)
    memcpy(dst, pElem, (size_t)es);        // 0x00409cf0..03
    arr->nCount++;                         // 0x00409d05..0b
    return 1;                              // 0x00409d0f
}
extern "C" __attribute__((naked)) void CDynArray_InsertAt(void)
{
    // entry: ECX=arr, EDX=elem, [ESP+4]=index; RET 0x4 pops the index
    __asm__ volatile(
        "pushl 4(%esp)\n\t"          // index
        "pushl %edx\n\t"            // elem
        "pushl %ecx\n\t"            // arr
        "call _CDynArray_InsertAt_impl\n\t"
        "addl $0xc,%esp\n\t"
        "ret $4\n\t");
}
RE_REPLACE_SIG(0x00409c40, CDynArray_InsertAt, "src/game/net_opcodes.cpp", "51538bd955");

// 0x00409d20: __attribute__((thiscall))(CNetSession *ECX, const uint32_t
// *pPeerMask [ESP+4], uint8_t opcode [ESP+8], const void *pData [ESP+0xc],
// int len [ESP+0x10], int extra [ESP+0x14]), RET 0x14 at 0x00409d40.
// Tail-forwards to 0x00414650 with reliable=1 (push order a5,a4,1,a3,a2,a1
// at 0x00409d28..3b -> callee sees (mask, op, data, len, 1, extra)), EAX
// passthrough. NOT self-testable (DirectPlay transport).
int __attribute__((thiscall)) CNetTransport_SendReliablePacketWrapper(CNetSession *transport,
        const uint32_t *pPeerMask, uint8_t opcode, const void *pData, int len, int extra)
{
    return CNetTransport_SendPacketByPeerMask(transport, pPeerMask, opcode, pData,
                                              (uint32_t)len, 1, extra); // 0x00409d3b
}
RE_REPLACE_SIG(0x00409d20, CNetTransport_SendReliablePacketWrapper, "src/game/net_opcodes.cpp", "8b4424148b");

// 0x00409820: __attribute__((thiscall))(CNetFileTransferManager *ECX,
// CNetSession *transport [ESP+4], const uint32_t *pPeerMask [ESP+8],
// FileXferCallback cb [ESP+0xc], void *cbCtx [ESP+0x10], const char *path
// [ESP+0x14], const char *displayName [ESP+0x18]), RET 0x18 (0x00409b15/
// 0x00409bd2/0x00409bed). Reads IN FULL against this session's asm.
// Frame: record ESP+0x18, savedPos/sum/scratch ESP+0x10..0x17, header pkt
// ESP+0x90 (0x4c), 500-byte read buffer ESP+0xdc (0040995f LEA ECX,[ESP+0xe4]
// with the CALL push = buffer at ESP+0xdc in the post-push view).
int __attribute__((thiscall)) CNetFileTransferManager_SendFile(CNetFileTransferManager *self,
        CNetSession *transport, const uint32_t *pPeerMask, FileXferCallback cb, void *cbCtx,
        const char *path, const char *displayName)
{
    SFileXferRecord rec;                       // 0x00409833..40 REP STOSD 0x1e
    memset(&rec, 0, sizeof(rec));

    rec.pFile = (CVirtualFile *)VFS_Open(g_pFileManager_5eaec0, path, g_StrModeRb_5414a4, STR_SRC_NFILE, 0x4e); // 0x0040983e..53
    if (rec.pFile == NULL)                     // 0x00409858 TEST / 0x0040985e
        return 0;

    rec.dwPeerMask = *pPeerMask;               // 0x0040986d..82
    uint32_t id;
    int slot = CNetPlayerTable_ResolveLocalPlayerSlot((uint8_t *)transport + 0x04); // 0x00409886/89 (ECX=transport+4)
    CNetSequenceCounter_NextSeq((CNetSeqCounter *)&transport->pNetIdCounters, slot, &id); // 0x0040988f LEA ECX,[EDI+0x4c] / CALL 0x00409892
    rec.id = id;                               // 0x00409897/9b
    CRT_strncpy(rec.name, displayName ? displayName : path, 0x3f); // 0x0040989f..b4 (00528220, ADD ESP,0xc at 0x004098c5)
    rec.state = -1;                            // 0x004098bd
    // size probe: Tell; Seek(0,2); Tell; Seek(cur,0) - vtbl +0x0c/+0x10 at
    // 0x004098cc..ec; store size +0x50 at 0x004098f8.
    CVirtualFile *f = rec.pFile;               // 0x004098b9/8c8
    int cur = f->vtable->Tell(f);              // 0x004098cc
    f->vtable->Seek(f, 0, 2);                  // 0x004098d3..d9 (PUSH 2/PUSH 0: Seek(offset=0, origin=2))
    int size = f->vtable->Tell(f);             // 0x004098e0
    f->vtable->Seek(f, cur, 0);                // 0x004098e7..ec (PUSH 0/PUSH EBX)
    rec.nSize = size;
    // chunk = (maxPacketSize >> 1) - 6 with SAR (signed) on transport+0x144
    // (0x004098fc MOV ECX,[ECX+0x144] / D1F9 / 83E906; store +0x58 at
    // 0x00409907); numChunks = (unsigned)(size+chunk) DIV chunk, stored as
    // WORD +0x5c (0x0040990b LEA EAX,[EDI+ECX] / F7F1 DIV / 0x00409916).
    int chunk = ((*(const int32_t *)((const uint8_t *)transport + 0x144)) >> 1) - 6;
    rec.nChunkSize = chunk;
    rec.nNumChunks = (uint16_t)((uint32_t)(size + chunk) / (uint32_t)chunk);
    // checksum pass: savedPos = Tell (0x0040991d -> local ESP+0x14); sum=0
    // (0x0040992c); Seek(0,2); remaining = Tell (0x0040993b); Seek(0,0)
    // (0x00409940..48); loop: n = remaining < 0x1f3 ? remaining : 0x1f3
    // (0x0040994b..55 CMP 0x1f3/JC), r = VReadCb(buf, n, 1, f) (0x00409966),
    // break when r <= 0 unsigned (0x0040996d JBE), accumulate via
    // 0x0040a660 (ECX=this, args (&sum ESP+0x10-slot, buf, n) 0x00409976..7f),
    // remaining -= n; JG loop (0x00409984..88). Seek(savedPos,0) at 0x0040998a..95.
    int savedPos = f->vtable->Tell(f);
    uint16_t sum = 0;
    f->vtable->Seek(f, 0, 2);
    uint32_t remaining = (uint32_t)f->vtable->Tell(f);
    f->vtable->Seek(f, 0, 0);
    uint8_t buf[0x1f4];                        // 500-byte buffer, frame ESP+0xdc
    for (;;) {
        uint32_t n = remaining < 0x1f3 ? remaining : 0x1f3;
        if (VFile_ReadWithProgressCallback_impl(buf, n, 1, f) == 0)
            break;                             // 0x0040996d JBE (r==0 unsigned)
        NetFile_AccumulateByteChecksum(self, &sum, buf, (int)n); // 0x0040a660 (later chunk; call reaches its hook)
        remaining -= n;
        if ((int32_t)remaining <= 0)
            break;                             // 0x00409988 JG loop
    }
    f->vtable->Seek(f, savedPos, 0);
    rec.wChecksum = sum;                       // 0x004099a5..ac WORD store +0x60 (running stays 0)
    // peers = popcount over the 16-entry bit table 0x005423f8 masked by the
    // ORIGINAL pPeerMask (EBX reload 0x00409998, EAX=[EBX] 0x004099aa; the
    // NEG/SBB/NEG pairs = (x!=0)?1:0), stored to +0x64/+0x68 both
    // (0x00409abe/ac5), allOk +0x6c = 1 (0x00409a73), cbCtx +0x74
    // (0x00409ad3 <- arg4), callback +0x70 (0x00409ae1 <- arg3).
    uint32_t m = *pPeerMask;
    int peers = 0;
    for (int i = 0; i < 16; i++)
        peers += (kNetPeerPriMask_5423f8[i] & m) ? 1 : 0;
    rec.nPendingAcks = peers;
    rec.nPendingDone = peers;
    rec.bAllOk = 1;
    rec.pCbCtx = cbCtx;
    rec.pCallback = cb;

    if (CDynArray_InsertAt_impl(self->transfers, &rec, -1) == 0) { // 0x00409ae8 CALL 0x00409c40, index PUSH -1 at 0x00409a6f
        CVirtualFile *tmp = rec.pFile;         // 0x00409af1/ff
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&tmp); // 0x00409b04
        return 0;                              // 0x00409b09/15
    }

    // header pkt: id <- rec.id (0x00409b18/20), name <- strlen+1 copy
    // (repne scasb 0x00409b33 + MOVSD/MOVSB 0x00409b47..53 - the ORIGINAL
    // does NOT zero the name padding, the trailing bytes hold old stack
    // garbage; the receive side reads the name by NUL only), size +0x44
    // (0x00409b55..66), chunkSize +0x48 (0x00409b3f/6f), checksum +0x4a
    // (0x00409b4b/59). Zeroing here only normalizes the unobservable
    // padding; every wire field the handlers read is identical.
    SNetFileHeaderPkt pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.id = rec.id;
    memcpy(pkt.name, rec.name, strlen(rec.name) + 1);
    pkt.size = (uint32_t)rec.nSize;
    pkt.chunkSize = (uint16_t)rec.nChunkSize;
    pkt.checksum = rec.wChecksum;

    uint8_t op = WireOpcode(0x32);             // 0x00409b61..8f (gate 0x00573d38 -> 0x00407520; MOV AL,[map+0x32])
    // wrapper gets the CALLER'S pPeerMask pointer (PUSH EBX 0x00409b9b), not
    // &rec.dwPeerMask; len 0x4c (PUSH 0x4c 0x00409b8d), extra 0 (0x00409b84).
    if (CNetTransport_SendReliablePacketWrapper(transport, pPeerMask, op, &pkt, 0x4c, 0) == 0) { // 0x00409b9c
        int idx = CNetFileXfer_FindTransferIndexById(self, pkt.id);    // 0x00409bb0 (RET 4; the PUSH 0 at 0x00409bac stays for a6d0)
        CNetFileXfer_CloseAndRemoveTransfer(self, (int32_t)idx, 0);    // 0x00409bb8 (idx, flag 0; RET 8)
        (void)rec;                             // 0x00409bbd..c1 (COMDAT-folded empty ~SFileXferRecord() dtor 0x00404200, no-op)
        return 0;                              // 0x00409bc6..d2
    }
    (void)rec;                                 // 0x00409bd5..d9 (COMDAT-folded empty ~SFileXferRecord() dtor 0x00404200, no-op)
    return 1;                                  // 0x00409be1/ed
}
RE_REPLACE_SIG(0x00409820, CNetFileTransferManager_SendFile, "src/game/net_opcodes.cpp", "81ecc00200");

// transfer-array helpers shared by the three receive handlers (all shapes
// read THIS session): the id scan is at a FIXED 0x78 stride from data+4
// (0x0040a19f ADD ECX,4 / 0x0040a1ab ADD ECX,0x78), the element view uses
// nElemSize (IMUL [EDI+0x8] at 0x0040a1d3/0x0040a2dc), and the removal at
// 0x0040a31b..77 memmoves the tail DOWN then, if bZeroInit, zeroes the
// freed last slot (STOSD/STOSB at 0x0040a34d..77).
static inline int XferFindById(CDynArray *arr, uint32_t id)
{
    int count = arr ? arr->nCount : 0;         // 0x0040a184..8d
    uint8_t *data = arr ? (uint8_t *)arr->pData : NULL; // 0x0040a18f..99
    for (int i = 0; i < count; i++)            // 0x0040a19b..b0
        if (*(const uint32_t *)(data + 4 + (size_t)i * 0x78) == id)
            return i;                          // 0x0040a1a4 JZ -> 0x0040a394 MOV EBP,EAX
    return -1;                                 // 0x0040a1b2 OR EBP,-1
}
static inline SFileXferRecord *XferRecordAt(CDynArray *arr, int idx)
{
    if (arr == NULL || idx >= arr->nCount)     // 0x0040a1bd..c8 (idx >= 0 checked by caller)
        return NULL;
    return (SFileXferRecord *)((uint8_t *)arr->pData + (size_t)idx * (uint32_t)arr->nElemSize); // 0x0040a1ce..d6
}
static inline void DynArrayRemoveAt(CDynArray *arr, int idx)
{
    if (arr == NULL || idx >= arr->nCount)     // 0x0040a31b..27
        return;
    int es = arr->nElemSize;                   // 0x0040a329
    uint8_t *dst = (uint8_t *)arr->pData + (size_t)idx * es; // 0x0040a32c..35
    int tail = arr->nCount - idx - 1;          // 0x0040a337 DEC
    if (tail > 0)                              // 0x0040a33a JLE
        CRT_memmove(dst, dst + es, (size_t)tail * es); // 0x0040a33f..45
    arr->nCount--;                             // 0x0040a34d..56
    if (arr->bZeroInit)                        // 0x0040a350..59
        memset((uint8_t *)arr->pData + (size_t)arr->nCount * es, 0, (size_t)es); // 0x0040a35d..77
}

// 0x00409ed0: __attribute__((thiscall))(CNetFileTransferManager *ECX,
// CNetSession *transport [ESP+4], const uint32_t *pFromDpid [ESP+8],
// const SNetFileHeaderPkt *pkt [ESP+0xc]), RET 0xc (0x00409ff1/0x0040a0fd/
// 0x0040a165). Receive side, opcode 0x32 header: open the destination file
// (mode 0x5414cc, n_file.cpp line 0xcc), append the record, ACK reply
// {id, ok} with wire op for logical 0x33. NOT self-testable (VFS, heap,
// DirectPlay). Read IN FULL against this session's asm (above).
int __attribute__((thiscall)) CNetFileTransferManager_OnReceiveFileHeader_32(CNetFileTransferManager *self,
        CNetSession *transport, const uint32_t *pFromDpid, const SNetFileHeaderPkt *pkt)
{
    SFileXferRecord rec;                       // 0x00409ede..eb REP STOSD 0x1e
    memset(&rec, 0, sizeof(rec));

    int slot = CNetPlayerTable_FindSlotByDPID((uint8_t *)transport + 0x04, pFromDpid); // 0x00409eeb..f2 (dpid ptr passed unchanged - digest:223)
    if (slot < 0)                              // 0x00409f04 JL -> 0x0040a159
        return 0;

    rec.dwPeerMask |= g_pPeerMaskSlots_5422c0[slot << 2]; // 0x00409f14 SHL EAX,4 / 0x00409f1f [EAX+0x5422c0] / OR+store 0x00409f25..2d (16-byte slots, digest:1539)
    rec.id = pkt->id;                          // 0x00409f31..34
    memcpy(rec.name, pkt->name, strlen(pkt->name) + 1); // 0x00409f38..5e (repne scasb + MOVSD/MOVSB; the copy is source-length based, digest:223)
    rec.nSize = (int32_t)pkt->size;            // 0x00409f53/62 +0x50
    uint32_t chunk = pkt->chunkSize;           // 0x00409f60/66 XOR+MOV CX = zero-extend WORD +0x48
    rec.nChunkSize = (int32_t)chunk;           // 0x00409f71 +0x58
    rec.nNumChunks = (uint16_t)(((uint32_t)pkt->size + chunk) / chunk); // 0x00409f6f/75 ADD, DIV (unsigned), +0x5c 0x00409f92
    rec.wChecksum = pkt->checksum;             // 0x00409f77/7c +0x60
    rec.state = 1;                             // 0x00409f8a +0x4c
    rec.pFile = (CVirtualFile *)VFS_Open(g_pFileManager_5eaec0, pkt->name, g_StrModeWb_5414cc, STR_SRC_NFILE, 0xcc); // 0x00409f1a/59/6a/7b PUSHes + CALL 0x004dbcf0; store 0x00409f9f..a1

    SNetFileReplyPkt reply;
    if (rec.pFile == NULL) {                   // 0x00409fa5 JNZ
        reply.id = rec.id;                     // 0x00409fa7/b4 (EDX = [ESP+0x1c] = rec.id)
        reply.status = 0;                      // 0x00409fab (MOV byte [..],AL; AL=0 from the NULL result)
        uint8_t op = WireOpcode(0x33);         // 0x00409faf..cf gate + MOV DL,[map+0x33]
        CNetTransport_SendReliablePacketWrapper(transport, &rec.dwPeerMask, op, &reply, 5, 0); // 0x00409fd2..fe0
        return 0;                              // 0x00409fe5..ff1
    }

    // inlined append (0x00409ff4..0x0040a0b0): EBX = nCount, realloc/zero/
    // memmove/copy identical to CDynArray_InsertAt at index=count; use the
    // repo impl (index -1 clamps to count - same result).
    CDynArray *arr = self->transfers;          // 0x00409ff4..f8 [ECX+0x10]
    if (arr != NULL && CDynArray_InsertAt_impl(arr, &rec, -1) != 0) {
        reply.id = rec.id;                     // 0x0040a0b3..bb
        reply.status = 1;                      // 0x0040a0a0
        uint8_t op = WireOpcode(0x33);         // 0x0040a0aa..c2: 0x00401d60(thiscall ECX=static table object 0x00573d1c, 0x33, RET 4) == gate 0x00573d38 + map[0x33]
        int sent = CNetTransport_SendReliablePacketWrapper(transport, &rec.dwPeerMask, op, &reply, 5, 0); // 0x0040a0c7..d4
        if (sent != 0)
            rec.state = 2;                     // 0x0040a0dd (DEAD store: only the stack copy is touched, the array element was copied before)
        (void)rec;                             // 0x0040a0e5..e9 (COMDAT-folded empty ~SFileXferRecord() dtor 0x00404200, no-op)
        return 1;                              // 0x0040a0ee..fd
    }

    // no array / realloc failed (0x0040a100..): close, delete the partial
    // file, NACK.
    {
        CVirtualFile *tmp = rec.pFile;         // 0x0040a100/0a
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&tmp); // 0x0040a10e..13
    }
    CRT_remove(rec.name);                      // 0x0040a118..1c (record+0x08, ADD ESP,4 at 0x0040a122)
    reply.id = rec.id;                         // 0x0040a122..39
    reply.status = 0;                          // 0x0040a13d
    uint8_t op = WireOpcode(0x33);             // 0x0040a12d..142 (0x00401d60 again)
    CNetTransport_SendReliablePacketWrapper(transport, &rec.dwPeerMask, op, &reply, 5, 0); // 0x0040a147..154
    return 0;                                  // 0x0040a159..65
}
RE_REPLACE_SIG(0x00409ed0, CNetFileTransferManager_OnReceiveFileHeader_32, "src/game/net_opcodes.cpp", "81ec800000");

// 0x0040a170: __attribute__((thiscall))(CNetFileTransferManager *ECX,
// CNetSession *transport [ESP+4], const uint8_t *pkt [ESP+8] =
// {id dword, chunkIdx WORD, data[]}), RET 0x8 (0x0040a385/a391). Receive
// side, opcode 0x34 chunk. Self-tested (M136z c3: mock VFS stream + sendArm).
// Read IN FULL against this session's asm; pkt = {id, chunkIdx +0x04,
// data +0x06} (MOV ESI,[EBX] 0x0040a17a / MOV DX,[EBX+4] 0x0040a1e5 /
// LEA EDX,[EBX+0x6] 0x0040a216).
int __attribute__((thiscall)) CNetFileTransferManager_OnReceiveFileChunk_34(CNetFileTransferManager *self,
        CNetSession *transport, const uint8_t *pkt)
{
    CDynArray *arr = self->transfers;          // 0x0040a17d [ECX+0x10]
    int idx = XferFindById(arr, *(const uint32_t *)pkt); // 0x0040a17a/184..b2
    if (idx < 0)                               // 0x0040a1b5 JL -> a388
        return 0;
    SFileXferRecord *rec = XferRecordAt(arr, idx); // 0x0040a1bd..d6 (nElemSize stride)
    if (rec == NULL)                           // 0x0040a1da JZ -> a388
        return 0;

    // seek: (WORD chunkIdx * (dword chunkSize +0x58), origin 0) at
    // 0x0040a1e2..f2 CALL [vtbl+0x10].
    CVirtualFile *f = rec->pFile;              // 0x0040a1e2 +0x48
    int chunkIdx = (int)*(const uint16_t *)(pkt + 4); // 0x0040a1e5 DX -> EDX zero-ext
    f->vtable->Seek(f, (int)((uint32_t)chunkIdx * (uint32_t)rec->nChunkSize), 0);

    // len: last = (int)(uint16)nNumChunks - 1; chunkIdx == last ?
    // (int32 nSize +0x50) - last*nChunkSize : nChunkSize (0x0040a1f9..0x0040a211).
    int last = (int)rec->nNumChunks - 1;
    int len;
    if (chunkIdx == last)
        len = rec->nSize - last * rec->nChunkSize; // 0x0040a206..0d
    else
        len = rec->nChunkSize;                 // 0x0040a211

    // running byte-sum over the payload (0x0040a214..29: MOVZX/ADD WORD
    // [ESI+0x62], only while len > 0).
    const uint8_t *pData = pkt + 6;            // 0x0040a216
    for (int i = 0; i < len; i++)
        rec->wRunChecksum = (uint16_t)(rec->wRunChecksum + pData[i]);

    // write + notify (0x0040a22b..3f: CALL [vtbl+0x2c] (data,len,1), then
    // 0x004de2c0 fastcall(f, written)).
    int written = (int)f->vtable->Write(f, pData, (uint32_t)len, 1); // vfs.h Write +0x2c
    CVirtualFile_NotifyWriteCallbacks(f, (uint32_t)written);

    int ok = (written == 1) ? 1 : 0;           // 0x0040a244..49 SETZ
    rec->nChunksDone++;                        // 0x0040a24c INC WORD +0x5e
    int done = (rec->nChunksDone == rec->nNumChunks) ? 1 : 0; // 0x0040a250..5a (16-bit compare)
    if (!done && ok)                           // 0x0040a25f..65: done==0 && ok!=0 -> a379
        return 1;

    // status (0x0040a26b..86): ok ? (done && wRunChecksum(+0x62) ==
    // wChecksum(+0x60)) : 0.
    int status = 0;
    if (ok && done && rec->wRunChecksum == rec->wChecksum)
        status = 1;

    // reply {rec->id, status}, wire op for logical 0x35 (gate + MOV CL,
    // [map+0x35] at 0x0040a28d..ac), DIRECT send 0x00414650 (not the
    // 0x00409d20 wrapper) with reliable=1, extra=0, &rec->dwPeerMask, len 5
    // (0x0040a2a4..b8).
    SNetFileReplyPkt reply;
    reply.id = rec->id;                        // 0x0040a286/92
    reply.status = (uint8_t)status;            // 0x0040a289
    uint8_t op = WireOpcode(0x35);
    int sent = CNetTransport_SendPacketByPeerMask(transport, &rec->dwPeerMask, op, &reply, 5, 1, 0); // 0x0040a2b8

    // reload the record under bounds (0x0040a2bd..e3: this->transfers,
    // idx < nCount, nElemSize stride); NULL -> return 1 (0x0040a2e1 JZ a379).
    rec = XferRecordAt(self->transfers, idx);
    if (rec == NULL)
        return 1;

    if (rec->pFile != NULL) {                  // 0x0040a2e9..ee
        CVirtualFile *tmp = rec->pFile;
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&tmp); // 0x0040a2f0..ff
    }
    // send FAILED and state > 0 -> delete the partial file
    // (0x0040a304..18: TEST EDI [send result]; state [ESI+0x4c]; name ESI+8).
    if (sent == 0 && rec->state > 0)
        CRT_remove(rec->name);

    // remove the record (inlined 0x0040a31b..77 on the FRESH self->transfers).
    DynArrayRemoveAt(self->transfers, idx);
    return 1;                                  // 0x0040a379/85
}
RE_REPLACE_SIG(0x0040a170, CNetFileTransferManager_OnReceiveFileChunk_34, "src/game/net_opcodes.cpp", "83ec0c538b");

// 0x0040a3a0: __attribute__((thiscall))(CNetFileTransferManager *ECX,
// CNetSession *transport [ESP+4], const uint32_t *pFromDpid [ESP+8],
// const SNetFileReplyPkt *pkt [ESP+0xc]), RET 0xc (0x0040a567/a573).
// Completion ACK on the SENDER side (dispatcher 0x004097ef..00 routes wire
// map[0x35] here; map[0x33] is handled inline at 0x00409704..92 - later
// chunk). Self-tested (M136z c3: real kernel32 CS at transport+0x34, mock close).
int __attribute__((thiscall)) CNetFileTransferManager_OnReceiveFileComplete_35(CNetFileTransferManager *self,
        CNetSession *transport, const uint32_t *pFromDpid, const SNetFileReplyPkt *pkt)
{
    CDynArray *arr = self->transfers;          // 0x0040a3aa [ECX+0x10]
    int idx = XferFindById(arr, pkt->id);      // 0x0040a3ae..e2
    if (idx < 0)                               // 0x0040a3ee JL -> a56a
        return 0;
    SFileXferRecord *rec = XferRecordAt(arr, idx); // 0x0040a3f6..0x0040a40f (nElemSize stride)
    if (rec == NULL)                           // 0x0040a40f JZ -> a56a
        return 0;

    // resolve the sender slot under the transport CS (+0x34): scan
    // pPlayers(+0x0c, stride 0x20) for dpid == *pFromDpid; no match -> -1
    // (0x0040a417..58, digest's M116_FindSlotLocked shape confirmed in the
    // asm: LeaveCS on BOTH paths, OR ESI,-1 only on the no-match exit).
    EnterCriticalSection(&transport->csLock);  // 0x0040a417..1f
    int slot = -1;
    int count = transport->nMaxPlayers;        // 0x0040a425 [EBX+0x14]
    if (count > 0) {                           // 0x0040a42c JLE
        uint32_t fromDpid = *pFromDpid;        // 0x0040a42e..35
        const SNetPlayerTableEntry *p = transport->pPlayers; // 0x0040a432 [EBX+0xc]
        for (int i = 0; i < count; i++) {      // 0x0040a437..41 (ADD EAX,0x20)
            if (p[i].dpid == fromDpid) {       // match: JMP 0x0040a445
                slot = i;
                break;
            }
        }
    }
    // single LeaveCS on each exit: match 0x0040a445..46, no-match
    // 0x0040a44e..55 (where OR ESI,-1 makes the slot -1 = our init value).
    LeaveCriticalSection(&transport->csLock);

    // per-peer completion callback (0x0040a458..70: fastcall(ctx +0x74,
    // name +0x08, slot, (int)pkt->status byte zero-extended)).
    if (rec->pCallback != NULL)
        rec->pCallback(rec->pCbCtx, rec->name, slot, (int)pkt->status);

    // bAllOk = (bAllOk != 0 && status != 0) (0x0040a472..8d), then
    // nPendingDone(+0x68)-- and early return while non-zero (0x0040a490..97).
    rec->bAllOk = (rec->bAllOk != 0 && pkt->status != 0) ? 1 : 0;
    rec->nPendingDone--;
    if (rec->nPendingDone != 0)
        return 1;

    // final completion callback with slot -1 and status = bAllOk
    // (0x0040a49d..b0: PUSH ECX=[EDI+0x6c] / PUSH -1).
    if (rec->pCallback != NULL)
        rec->pCallback(rec->pCbCtx, rec->name, -1, rec->bAllOk);

    // reload under bounds (0x0040a4b2..de with the saved idx); NULL -> 1.
    rec = XferRecordAt(self->transfers, idx);
    if (rec == NULL)
        return 1;

    if (rec->pFile != NULL) {                  // 0x0040a4e2..f8
        CVirtualFile *tmp = rec->pFile;
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&tmp);
    }
    // remove the record (inlined 0x0040a4fd..559 on the fresh array).
    DynArrayRemoveAt(self->transfers, idx);
    return 1;                                  // 0x0040a55b/67
}
RE_REPLACE_SIG(0x0040a3a0, CNetFileTransferManager_OnReceiveFileComplete_35, "src/game/net_opcodes.cpp", "83ec088b44");

// ---------------------------------------------------------------------------
// chunk-4 (P116k): the sender's per-tick chunk push and the byte checksum.
// 0x0040a580 is self-tested since M136z c3 (mock stream Read + the netst_sendArm
// 0x00414650 arms); it was originally read IN FULL against the disassembly of its body
// THIS session (2026-11-04; body 0x0040a580..0x0040a652, size 213) - every
// comment address below is from that asm. ABI: thiscall(self, transport
// [ESP+4], rec [ESP+8]) RET 8 - pinned by the frame math: ESI = [ESP+0x414]
// at 0x0040a589 = arg2 (after SUB ESP,0x400 + PUSH EBX/EBP/ESI), and ECX for
// the send = [ESP+0x420] at 0x0040a610 = arg1 (the vtable Read CALL left ESP
// at ESP_e-0x410 because its RET 0xc popped its own 3 pushed args, then
// 0x0040a605..0c push 3). The single caller is 0x00409dbb (not rebuilt).
// ---------------------------------------------------------------------------

// 0x0040a580: send record's next chunk as wire op 0x34: payload
// { id, chunkIdx WORD, data[len] } at 0x0040a59a/0x0040a5a2, data area 0x3fa
// bytes inside the 0x400 frame (LEA ECX,[ESP+0x1a] 0x0040a5c5 vs LEA
// EAX,[ESP+0x1c] 0x0040a617 = ESP_e-0x400). len = chunkSize, or for the LAST
// chunk (chunksDone == numChunks-1, 0x0040a5a7..ad) size - chunkSize*last
// (IMUL/SUB 0x0040a5b1..ba). Read via vtable +0x20 (0x0040a5d0 CALL
// [EAX+0x20]) with (buf, 1, len); got=0 -> return 0 after
// CVirtualFile_NotifyReadCallbacks(f, got) (0x0040a5d5..d9, fastcall ECX/EDX,
// bare RET - the body walks the global registry 0x5e94d8..0x5e94e8). Send
// 0x00414650 with ECX = the transport arg, mask = ESI itself (PUSH ESI
// 0x0040a61d; &rec->dwPeerMask == rec), op map[0x34] under the
// 0x00573d38/0x00573d3c gate (0x0040a5f1..ff, 0x0040a60d), len+6, reliable 1,
// extra 0 (0x0040a605..1e). On a non-zero send result (0x0040a623..25 TEST
// EAX,EAX / JZ 0x0040a643): INC word chunksDone +0x5e (0x0040a62d),
// bytesSent +0x54 += len (0x0040a627..35), and state +0x4c = -3 iff
// bytesSent == size (0x0040a638..3c). Return 1 (0x0040a646) even if the send
// failed; return 0 only on the empty read (0x0040a5e2..ee).
int __attribute__((thiscall)) CNetFileTransferManager_SendNextChunk_34(
    CNetFileTransferManager *self, void *transport, SFileXferRecord *rec)
{
    (void)self;                                        // ECX never read
    uint8_t frame[0x400];                              // 0x0040a580 SUB ESP,0x400
    uint32_t id = rec->id;                             // 0x0040a593 MOV EAX,[ESI+4]
    uint16_t chunkIdx = rec->nChunksDone;              // 0x0040a59e MOV AX,[ESI+0x5e]
    memcpy(frame, &id, 4);                             // 0x0040a59a MOV [ESP+0x10],EAX
    memcpy(frame + 4, &chunkIdx, 2);                   // 0x0040a5a2 MOV [ESP+0x14],AX
    int nLast = (int)rec->nNumChunks - 1;              // 0x0040a590/96 + 0x0040a5a7 DEC ECX
    int len;
    if ((int)chunkIdx == nLast)                        // 0x0040a5a8 AND EAX,0xffff; 0x0040a5ad CMP; 0x0040a5af JNZ
        len = rec->nSize - rec->nChunkSize * nLast;    // 0x0040a5b1..ba IMUL EDX,ECX / SUB EBX,EDX
    else
        len = rec->nChunkSize;                         // 0x0040a5be
    CVirtualFile *f = rec->pFile;                      // 0x0040a5c1 MOV EDI,[ESI+0x48]
    uint32_t got = f->vtable->Read(f, frame + 6, 1, (uint32_t)len); // 0x0040a5c4..d0
    CVirtualFile_NotifyReadCallbacks(f, got);          // 0x0040a5d3..d9 (EBP = EAX)
    if (got == 0)                                      // 0x0040a5de TEST EBP,EBP
        return 0;                                      // 0x0040a5e2..ee
    uint8_t op = WireOpcode(0x34);                     // 0x0040a5f1..ff, 0x0040a60d
    int sent = CNetTransport_SendPacketByPeerMask(
        transport, &rec->dwPeerMask, op, frame, (uint32_t)(len + 6), 1, 0); // 0x0040a605..1e
    if (sent != 0) {                                   // 0x0040a623..25
        rec->nChunksDone = (uint16_t)(rec->nChunksDone + 1); // 0x0040a62d INC word [ESI+0x5e]
        int total = rec->nBytesSent + len;             // 0x0040a627/31
        rec->nBytesSent = total;                       // 0x0040a635
        if (total == rec->nSize)                       // 0x0040a638 CMP EAX,ECX
            rec->state = -3;                           // 0x0040a63c 0xfffffffd
    }
    return 1;                                          // 0x0040a646
}
RE_REPLACE_SIG(0x0040a580, CNetFileTransferManager_SendNextChunk_34, "src/game/net_opcodes.cpp", "81ec000400");

// 0x0040a660: thiscall(self, uint16_t *pSum [ESP+4], const uint8_t *pData
// [ESP+8], int n [ESP+0xc]), RET 0xc. pSum points at the record's
// wChecksum/wRunChecksum WORD; n = the 499-byte window of SendFile
// (0x00409976..7f call site, chunk 3). *sum += *buf n times, 16-bit wrap
// (the caller's loop calls it per block). Self-tested.
void __attribute__((thiscall)) NetFile_AccumulateByteChecksum(void *self, uint16_t *pSum,
                                                              const uint8_t *pData, int n)
{
    (void)self;
    for (int i = 0; i < n; i++)
        *pSum = (uint16_t)(*pSum + pData[i]);
}
RE_REPLACE_SIG(0x0040a660, NetFile_AccumulateByteChecksum, "src/game/net_opcodes.cpp", "8b54240c33");

// ---------------------------------------------------------------------------
// I122 (M117 leftovers): the two transfer-manager helpers. ASM read IN FULL
// THIS session against decomp/strat_all.asm (tools/scripts/asm.py).
// ---------------------------------------------------------------------------

// 0x0040a690 CNetFileXfer_FindTransferIndexById: thiscall(ECX = mgr), stack
// id, RET 4 (57 B). 0040a690..: arr = [ECX+0x10]; count = arr ? arr->nCount : 0
// (0040a694..9d); base = arr ? arr->pData : 0 (0040a69f..a7); if count <= 0 the
// scan is skipped (0040a6ab JLE) and 0040a6c2 returns -1 (OR EAX,-1); the scan
// walks base+0x04 (the record id, 0040a6b3 ADD ECX,4) with stride 0x78
// (0040a6bb) and returns the index on a match (0040a6b8 JZ -> 0040a6c5).
int32_t __attribute__((thiscall)) CNetFileXfer_FindTransferIndexById(
        CNetFileTransferManager *self, uint32_t id)
{
    CDynArray *arr = self->transfers;                       // 0040a690
    int32_t count = (arr != NULL) ? arr->nCount : 0;        // 0040a694..9d
    uint8_t *p = (arr != NULL) ? (uint8_t *)arr->pData : NULL; // 0040a69f..a7
    if (count > 0) {                                        // 0040a6ab JLE
        p += 0x04;                                          // 0040a6b3
        for (int32_t i = 0; i < count; i++) {               // 0040a6be/6c0
            if (*(uint32_t *)p == id)                       // 0040a6b6 CMP ESI,[ECX]
                return i;                                   // 0040a6b8 JZ 0040a6c5
            p += 0x78;                                      // 0040a6bb ADD ECX,0x78
        }
    }
    return -1;                                              // 0040a6c2 OR EAX,0xffffffff
}
RE_REPLACE_SIG(0x0040a690, CNetFileXfer_FindTransferIndexById, "src/game/net_opcodes.cpp", "8b41105685");

// 0x0040a6d0 CNetFileXfer_CloseAndRemoveTransfer: thiscall(ECX = mgr), stack
// (idx [ESP+0x10], flag [ESP+0x14] after three pushes), RET 8 (238 B).
// Record pick 0040a6d5..f8/0x7ae..b9: arr = self->transfers; NULL -> no record;
// idx < 0 -> the LAST element pData+nElemSize*(nCount-1); idx >= 0 but >=
// nCount -> no record. No record -> return 0 (0040a6fa..03). Close 0040a706:
// rec->pFile != 0 -> thiscall VFS_CloseFile(fs = [0x005eaec0], &slot) where
// slot is a STACK COPY of rec->pFile: 0040a713 MOV [ESP+0x10],EAX, then 0040a717
// LEA EAX,[ESP+0x10] (the original never zeroes rec+0x48). Remove 0040a721 [ESP+0x14]:
// flag == 0 AND rec->state (+0x4c) > 0 -> CRT_remove(rec->name, +0x08).
// Shift 0040a73c..: reload self->transfers (may have changed); idx < 0 ->
// idx = count-1; idx >= count -> return 1 WITHOUT touching anything (0040a751
// JGE 0040a7a3). memmove(dst, dst+elem, ((count-idx)-1)*elem) via 0x00527ee0
// (cdecl, ADD ESP,0xc) when the tail count is > 0 (0040a762 JLE skips). Then
// nCount-- (0040a777..80) and, only when the CDynArray bZeroInit byte at
// +0x14 is non-zero (0040a77a/85 JZ), zero the now-unused last slot
// (pData + nElemSize*newCount; STOSD/STOSB at 0040a79a/a1) - the original's
// "free" is just a CDynArray size decrement. Always return 1 after that block.
int32_t __attribute__((thiscall)) CNetFileXfer_CloseAndRemoveTransfer(
        CNetFileTransferManager *self, int32_t idx, int flag)
{
    CDynArray *arr = self->transfers;                       // 0040a6d5
    uint8_t *rec;
    if (arr == NULL)                                        // 0040a6dc..e4
        rec = NULL;
    else if (idx >= 0) {                                    // 0040a6e6..e8 JGE 0040a7ae
        if (idx < arr->nCount)                              // 0040a7ae..b1
            rec = (uint8_t *)arr->pData + (size_t)arr->nElemSize * (size_t)idx; // 0040a6f2..f8
        else
            rec = NULL;                                     // 0040a7b7
    } else {
        rec = (uint8_t *)arr->pData
              + (size_t)arr->nElemSize * (size_t)(arr->nCount - 1); // 0040a6ee..f8
    }
    if (rec == NULL)                                        // 0040a6fa..fc
        return 0;                                           // 0040a6fe..03
    SFileXferRecord *x = (SFileXferRecord *)rec;
    CVirtualFile *fileSlot = x->pFile;                      // 0040a706..13 (stack copy)
    if (fileSlot != NULL)                                   // 0040a70b
        VFS_CloseFile(g_pFileManager_5eaec0, (void **)&fileSlot);    // 0040a70d..1c (fs = [0x005eaec0])
    if (flag == 0 && x->state > 0)                          // 0040a721..2e
        CRT_remove(x->name);                                // 0040a730..39 (ADD ESI,8 = rec+0x08)
    arr = self->transfers;                                  // 0040a73c (reload)
    if (arr != NULL) {
        int32_t count = arr->nCount;                        // 0040a743
        if (idx < 0)                                        // 0040a746..48
            idx = count - 1;                                // 0040a74a
        else if (idx >= count)                              // 0040a74f..51
            return 1;                                       // JGE 0040a7a3
        int32_t elem = arr->nElemSize;                      // 0040a753
        uint8_t *dst = (uint8_t *)arr->pData + (size_t)elem * (size_t)idx; // 0040a756..5f
        int32_t nMove = (count - idx) - 1;                  // 0040a75d..61
        if (nMove > 0)                                      // 0040a762..64
            CRT_memmove(dst, dst + elem, (size_t)elem * (size_t)nMove); // 0040a769..74
        count -= 1;                                         // 0040a77d
        arr->nCount = count;                                // 0040a780
        if (arr->bZeroInit != 0)                            // 0040a77a..85 (CDynArray +0x14)
            memset((uint8_t *)arr->pData + (size_t)elem * (size_t)count, 0, (size_t)elem); // 0040a787..a1
    }
    return 1;                                               // 0040a7a3..ab
}
RE_REPLACE_SIG(0x0040a6d0, CNetFileXfer_CloseAndRemoveTransfer, "src/game/net_opcodes.cpp", "538bd95657");

// 0x0040aaa0 NetSend_BroadcastOpcode_43: __fastcall(pTransport ECX, pPacket EDX),
// plain RET (62 B; M117 leftover, I122). 0040aaa0..ae: PUSH ECX (a local slot),
// EAX=[0x00573d38]; ESI=EDX (packet); EDI=ECX (transport); table gate 0040aab0
// CALL 0x00407520 when zero. 0040aab5: local = [0x005745b8] (the broadcast peer
// mask global, stored over the PUSH ECX slot at [ESP+0xc] = E-4). The CALL at
// 0040aad5 pushes 6 dwords with NO ADD ESP (0x00414650 RET 0x18):
// (this = transport, &local(mask copy), opcode, pPacket, 0x10, 1, 0).
// 0040aac9 MOV CL,[map+0x43] keeps the transport pointer in ECX's UPPER BYTES
// and pushes the whole ECX (0040aad1). Re-grepped THIS session: the opcode slot
// [ESP+0x40] inside 0x00414650 has exactly five refs - byte reads 004146cf,
// 004146e0 (CL -> OR CL,0x80) and 00414716, one dword WRITE 0041480e and one
// dword READ 00414881; LAB_00414809 (00414809-12) is the only entry into that
// loop (the body's back edge 00414888 JL comes from inside it), and it stores
// [EBX+0x14] over the pushed dword BEFORE any read at 00414881 - so the caller's
// upper 24 bits are never consumed; the byte alone is equivalent (same proof as
// the M144-16 rows for 0x0040df10 / 0x0040eb70).
// M144-17: the hook returns int. The epilogue 0040aada POP EDI / POP ESI /
// POP ECX / RET (0040aadd) touches no register but EAX, so EAX = the CALL
// 0x00414650 result passes through to the caller - the shipped self-test already
// compares it via st.ret (mask 0 -> 1; mask != 0 + pool NULL -> 0). `return`ing
// the call makes that contract explicit (GCC emits the tail-call) instead of
// trusting a void epilogue to keep EAX.
// Self-tested since M136z c3 (the netst_sendArm arms in st_net_opcodes.cpp make
// the 0x00414650 tail-call deterministic; the old skip cited st_net_transport.cpp:8).
int __attribute__((fastcall)) NetSend_BroadcastOpcode_43(void *pTransport, const void *pPacket)
{
    if (g_bNetOpcodeTableInit_573d38 == 0)              // 0040aaaa..ae
        NetOpcodeTable_Initialize();                    // 0040aab0 CALL 0x00407520
    uint32_t mask = g_5745b8;                           // 0040aab5/aabc (local slot)
    return CNetTransport_SendPacketByPeerMask(
        pTransport, &mask,                              // 0040aacd/aad2 arg1
        g_abyWireOpcodeTable_573d3c[0x43],              // 0040aac0/aac9 (byte; upper = this in the original PUSH ECX)
        pPacket,                                        // 0040aacc PUSH ESI
        0x10, 1, 0);                                    // 0040aac7/aaabc/aaba
}
RE_REPLACE_SIG(0x0040aaa0, NetSend_BroadcastOpcode_43, "src/game/net_opcodes.cpp", "51a1383d57");

// 0x0040aae0 NetSend_PeerOpcode_44: __fastcall(pTransport ECX, pNetId EDX,
// pData12 + uExtra on the stack), RET 8 (118 B; M117 leftover, I122).
// 0040aae3/e8: uNetId = *pNetId (kept in ESI? no: ESI = ECX transport; EAX/EDX
// carry uNetId). 0040aaee..f6: ECX = [transport+0x50] (the slot-index shift;
// SHR EDX,CL masks the count to 0x1f), EDX <<= 4 (table STRIDE 0x10 - Ghidra's
// "*4" and the M117 reply's index math are wrong at the byte level) and the
// mask dword is read from [0x005422c4 + (uNetId >> shift)*0x10] (globals.h
// kNetSlotPeerMasks_5422c4, 4 x {dword mask, 12 pad}). Payload = 5 dwords at
// E-0x14: {uNetId, pData12[0], pData12[1], pData12[2], uExtra} (0040aaea/ab06/
// ab1a/ab23/ab11), the peer mask lives in its own slot E-0x18 (0040ab00) and
// the CALL passes &maskSlot + 5 more dwords (no ADD ESP; 0x00414650 RET 0x18):
// (this, &peerMask, map[0x44] (AL over the old EAX=[0x00573d38] - only the byte
// is consumed by the rebuilt callee), &payload, 0x14, 1, 0). Gate + init at
// 0040ab15..29 happens AFTER the payload stores, BEFORE the map byte read
// (0040ab2e/3c). RET 8 pops the two stack args.
// M144-17: the hook returns int. Epilogue 0040ab4f POP ESI / 0040ab50 ADD ESP,0x18 /
// 0040ab53 RET 8 changes nothing but EAX, so EAX = the CALL 0x00414650 result passes
// through to the caller (the 1998 caller at 0x00465cb2 discards it; our self-test
// compares it). `return`ing the call keeps that contract instead of trusting a void
// epilogue to leave EAX alone.
// Self-tested since M136z c3 (same 0x00414650 arms as aaa0 above).
int __attribute__((fastcall)) NetSend_PeerOpcode_44(
        void *pTransport, const uint32_t *pNetId, const uint32_t *pData12, uint32_t uExtra)
{
    uint32_t uNetId = *pNetId;                                       // 0040aae3..ea
    uint32_t shift = *(const uint32_t *)((const uint8_t *)pTransport + 0x50); // 0040aaee
    uint32_t peerMask = kNetSlotPeerMasks_5422c4[
        (uNetId >> (shift & 0x1fu)) * 4u];                           // 0040aaf1..f6 (SHL 4 = stride 0x10)
    uint32_t payload[5];
    payload[0] = uNetId;                                             // 0040aaea
    payload[1] = pData12[0];                                         // 0040ab04..0c
    payload[3] = pData12[2];                                         // 0040ab1e..23
    payload[2] = pData12[1];                                         // 0040ab0e..1a
    payload[4] = uExtra;                                             // 0040ab0a..11
    if (g_bNetOpcodeTableInit_573d38 == 0)                           // 0040ab15..27
        NetOpcodeTable_Initialize();                                 // 0040ab29
    return CNetTransport_SendPacketByPeerMask(
        pTransport, &peerMask,                                       // 0040ab42/47 arg1
        g_abyWireOpcodeTable_573d3c[0x44],                           // 0040ab2e/3c (byte; upper = old EAX,
                                                                     // dead: slot [ESP+0x40] byte-only reads,
                                                                     // proof in the 0x0040aaa0 row above)
        payload, 0x14, 1, 0);                                        // 0040ab38..41 + PUSH 1/0
}
RE_REPLACE_SIG(0x0040aae0, NetSend_PeerOpcode_44, "src/game/net_opcodes.cpp", "83ec188b02");

// 0x0040ad70 CNetPlayerStateSync_OnReceivePlayerString_39: thiscall(self ECX),
// 5 stack args (arg2 = pointer TO the sender peer id, arg5 = payload pointer;
// args 1/3/4 never read), RET 0x14, always returns 1 (119 B; M117 leftover,
// I122). idx = (int8)payload[4] (MOVSX 0040ad78); id = *arg2.
// Gate 0040ad88..9a: when id != self[0x14+idx*4] (the CMP pair 0040ad88/8c is
// the SAME inequality twice), clear self[0x34+idx*4] and self[0x24+idx*4] and
// store the new id. String gate 0040ada4: copy only while payload[0] (u32
// sequence) is ABOVE self[0x34+idx*4] (JBE skips; unsigned - self+0x34 was just
// zeroed by the id gate when the id differs, so a fresh id always takes the
// string when payload[0] != 0). Copy: SCASB from payload+5 finds the NUL at
// index s; ECX = -(s+2) -> NOT = s+1 and SUB EDI,ECX leaves ESI = payload+5
// (0040adb0..c1) - strlen(payload+5) PLUS 1 bytes copied (dword tail then byte
// tail), i.e. the whole string INCLUDING its terminator; dest = self + 0x44 +
// idx*0x100 (0040adaa SHL EAX,8 / 0040adb3).
// Finally self[0x34+idx*4] = payload[0] (0040add1..d7).
int32_t __attribute__((thiscall)) CNetPlayerStateSync_OnReceivePlayerString_39(
        void *self, uint32_t param1, const uint32_t *pSenderPeerId,
        uint32_t param3, uint32_t param4, const uint8_t *pPayload)
{
    (void)param1; (void)param3; (void)param4;
    uint8_t *base = (uint8_t *)self;
    int32_t idx = (int32_t)(int8_t)pPayload[4];              // 0040ad78 MOVSX EAX,[EBX+4]
    uint32_t id = *pSenderPeerId;                            // 0040ad7c/86
    if (*(uint32_t *)(base + 0x14 + idx * 4) != id)          // 0040ad81..8e (CMP pair = same test twice)
    {
        *(uint32_t *)(base + 0x34 + idx * 4) = 0;            // 0040ad92
        *(uint32_t *)(base + 0x24 + idx * 4) = 0;            // 0040ad96
        *(uint32_t *)(base + 0x14 + idx * 4) = id;           // 0040ad9a
    }
    uint32_t seq = *(const uint32_t *)pPayload;              // 0040ada2
    if (seq > *(uint32_t *)(base + 0x34 + idx * 4))          // 0040ada4 JBE unsigned
    {
        size_t len = strlen((const char *)pPayload + 5) + 1u;// 0040adb7..bb (NOT leaves s+1)
        memcpy(base + 0x44 + idx * 0x100, pPayload + 5, len);// 0040adbd..cf (ESI = payload+5 after SUB EDI,ECX)
        *(uint32_t *)(base + 0x34 + idx * 4) = seq;          // 0040add1..d7
    }
    return 1;                                                // 0040adde
}
RE_REPLACE_SIG(0x0040ad70, CNetPlayerStateSync_OnReceivePlayerString_39, "src/game/net_opcodes.cpp", "538b5c2418");

// ---------------------------------------------------------------------------
// 128-fix-13a (session 327): standalone-only rebuilds of the CNetPacketHandler
// vtable family (.rdata tables fptr_0053b108..fptr_0053b5d8, src/data/rdata.c).
// The slot values are LAB_ blocks (no function entry): check_hooks rule (a)
// forbids RE_REPLACE there, so NOTHING is registered in the proxy build - the
// slots keep their original bytes and the original code runs. In the standalone
// exe Strat_ApplyExtraVtableFixups (src/core/standalone_init.cpp) writes these
// pointers into the .o_rdata slot VAs; rdata.c itself is untouched.
// Vtable layout (CNetPacketHandlerVtbl, src/game/net_transport.cpp:138):
//   +0x00 ScalarDeletingDtor, +0x04 HandlePacket, +0x08 Update,
//   +0x0c PreSendHook, +0x10 PostSendHook.
// ABI: every caller in the exe is rebuild code calling through that typedef
// (thiscall, CALLER pops the stack args), so the bodies here are plain thiscall
// (RET 0). The original thunk tails RET 4 / RET 0x14 (callee pop) are MSVC6's
// thiscall-and-pop form; no 1998 code runs in the standalone exe, so those
// tails are unreachable here. The 0x18-byte object and its vptr stores come
// from the ctor LABs read THIS session (decomp/strat_all.asm 00407ba0..00407bc2:
// new 0x18 via 0x00523420, zero +0x04..+0x0c, [EAX]=0x0053b108): those three
// words are CNetPacketHandler.bHasUpdate/+0x08/+0x0c (net_transport.cpp:145).
// ---------------------------------------------------------------------------
#ifdef STRAT_STANDALONE
extern "C" {

// 0x00407bd0 (LAB_00407bd0): ONE instruction, `c2 0400 RET 4` (asm.py dump
// THIS session): the Update() of every handler class that has none.
void __attribute__((thiscall)) NetPacketHandler_Update_Noop_00407bd0(void *self, void *transport)
{
    (void)self; (void)transport;
}

// 0x00407be0 (LAB_00407be0): ONE instruction, `c2 1400 RET 0x14` (asm.py dump
// THIS session): the default PreSendHook/PostSendHook of the family.
void __attribute__((thiscall)) NetPacketHandler_SendHook_Noop_00407be0(
    void *self, void *transport, void *pDpidFrom, void *pDpidTo, uint32_t opcode, void *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)opcode; (void)pBody;
}

// 0x0040b120 (LAB_0040b120, asm.py dump THIS session, 0040b120..0040b13d whole):
// scalar deleting dtor of the BASE handler class - entry 0 of every table of
// the family: AL=[E+4] flags; ESI=ECX; MOV [ESI],0x0053b120 (re-store the BASE
// vftable: the derived part is destructed); if flags&1 -> Mem_Free(ESI)
// (CALL 0x00523220); EAX=ESI; RET 4.
void *__attribute__((thiscall)) NetPacketHandler_ScalarDeletingDtor_Base_0040b120(
    void *self, uint32_t flags)
{
    *(void **)self = g_p_53b120;       // 0x0040b129 MOV dword [ESI],0x53b120 (always, TEST before)
    if ((uint8_t)flags & 1)            // 0x0040b120 MOV AL,[E+4] / 0x0040b127 TEST AL,1
        Mem_Free(self);                // 0x0040b131..37 PUSH ESI; CALL 0x00523220; ADD ESP,4
    return self;                       // 0x0040b13a MOV EAX,ESI
}

} // extern "C"

// ---------------------------------------------------------------------------
// 128-fix-13a batch B1 (session 327): the first six HandlePacket (+0x04) slots
// of the family, fptr_0053b108/148/170/198/1c0/210 entry 1. Each body read
// IN FULL from asm.py dumps THIS session (addresses in the comments); args are
// the CNetPacketHandlerVtbl HandlePacket shape (thiscall; this, pTransport =
// g_NetSession-style CNetSession, pDpidFrom, pDpidTo, dwOpcode, pBody - the
// slots decoded from the PUSH'd args at [ESP+0x10..0x24] after each prologue).
// Callee names come from src/core/rebuilt_callees.h (all six targets there are
// hooked RE_REPLACE functions, so RE_FUNC binds them by name in standalone).
// ---------------------------------------------------------------------------
#define RE_ProcessReceivedAck \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00415520)
#define RE_HandleIncomingPacket \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t, const void *), 0x00401700)
#define RE_ApplyReceivedStatePacket \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const uint8_t *), 0x00406ea0)
#define RE_PurgeQueuesForPlayerSlot \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x00412070)
#define RE_RemovePlayerByDPID \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const uint32_t *), 0x00413120)
#define RE_NotifySessionLost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x004131f0)
#define RE_BroadcastFullTableIfHost \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00413210)
#define RE_AddPlayerToTable \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t *, char *), 0x00412f40)

extern "C" {

// 0x00407bf0 (fptr_0053b108 e1; asm 00407bf0..00407c6e whole, THIS session):
// lazy opcode-table init; if dwOpcode == wire(0x03): ProcessReceivedAck
// (transport, *pDpidFrom, pBody[0]) once (0x00407c25..27). Else payload form
// WORD count (0x00407c3e CMP word [EBX],SI, signed) + count DWORD ack ids
// starting at pBody+2, stride 4 (0x00407c47 LEA EDI,[EBX+2] / 0x00407c5e ADD
// EDI,4), each ProcessReceivedAck(transport, *pDpidFrom, ack). Always 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_ProcessAcks_00407bf0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)pDpidTo;
    if (!g_bNetOpcodeTableInit_573d38)                 // 0x00407bf0 TEST [0x573d38]
        NetOpcodeTable_Initialize();                   // 0x00407bfd CALL 0x00407520
    if (dwOpcode == (uint32_t)(uint8_t)g_abyWireOpcodeTable_573d3c[0x03]) { // 0x00407c0a..13
        RE_ProcessReceivedAck(transport, *pDpidFrom,   // 0x00407c1d/1f PUSH order:
                              *(const uint32_t *)pBody); // senderDpid, ackSeqId
        return 1;                                      // 0x00407c2c
    }
    int16_t n = (int16_t)*(const uint16_t *)pBody;     // 0x00407c3e + 0x00407c5a MOVSX
    if (n > 0) {                                       // 0x00407c41 JLE 0x00407c65
        const uint32_t *ack = (const uint32_t *)(pBody + 2);   // 0x00407c47
        for (int32_t i = 0; i < n; i++, ack = (const uint32_t *)((const uint8_t *)ack + 4))
            RE_ProcessReceivedAck(transport, *pDpidFrom, *ack); // 0x00407c51..55
    }
    return 1;                                          // 0x00407c68
}

// 0x00407e50 (fptr_0053b148 e1; asm 00407e50..00407fc5 + tail-jump loop
// 0x00407fc8..fcf THIS session): player-table messages on CNetSession:
// gate = [transport+0x138] (0x00407e58), dwOpcode switch 3 / 5 / 0x31.
// PlayerTable sub-object = transport+4 (its count nMaxPlayers @+0x14 and
// pPlayers @+0xc are the same typed fields the I65 keep-alive code uses;
// entry dpid @+0, stride 0x20; CS = transport+0x34 csLock).
//  3 (add): pBody[4]==1 -> AddPlayer(table, pBody+0x8,
//      name ptr = pBody[0x20] dword) (0x00407e6f..8a: PUSH ECX=[EAX+0x20] then
//      ADD EAX,0x8 + PUSH EAX -> (pDpid = pBody+0x8, pName = value@+0x20);
//      A984l fixed the old "&(pBody+0x28)" reading).
//  5 (leave, gate==0, 0x00407f43..): pBody[4]!=1 -> 1; else CS, find entry
//      with dpid == pBody[8] (0x00407f72), LeaveCS; found at index 0 ->
//      RemovePlayerByDPID(table, pBody+8) (0x00407f97..a1); always 1 (the
//      original drops found-with-index>0 and not-found at 0x00407f95 JNZ).
//  5 (leave, gate!=0, 0x00407ea2..): pBody[4]!=1 -> 1; else CS + same search
//      (0x00407ed9 loop; found at fc8 LeaveCS JMP ef3, miss -> ESI=-1), then
//      PurgeQueuesForPlayerSlot(transport, ESI) + RemovePlayerByDPID +
//      Broadcast; 1.
//  0x31: gate==0 -> NotifySessionLost(table), return 0 (0x00407fb7..bf);
//        gate!=0 -> NotifySessionLost + Broadcast, return 1 (0x00407f26..37).
//  other opcode: 0 (0x00407fbf).
uint32_t __attribute__((thiscall)) NetPacketHandler_PlayerTableMessages_00407e50(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)pDpidFrom; (void)pDpidTo;

    void *table = (char *)transport + 0x04;            // 0x00407e80/eb9 LEA EDI,[EBP+4]
    uint32_t gate = *(const uint32_t *)((char *)transport + 0x138); // 0x00407e58
    CRITICAL_SECTION *cs = &transport->csLock;         // 0x00407ebf LEA EBX,[EDI+0x30]

    if (gate == 0) {                                   // 0x00407e64 JZ 0x00407f43
        if (dwOpcode == 5) {                           // 0x00407f46 JNZ -> 0x31 test
            if (*(const uint32_t *)(pBody + 4) == 1) { // 0x00407f4c CMP [EDX+4],1
                EnterCriticalSection(cs);              // 0x00407f59 CALL [0x60058c]
                int32_t idx = -1;                      // 0x00407f90 OR ESI,-1 (miss)
                int32_t n = *(const int32_t *)((char *)table + 0x10); // [EDI+0x10]
                if (n > 0) {                           // 0x00407f66 JLE 0x00407f89
                    const uint32_t want = *(const uint32_t *)(pBody + 8); // 0x00407f6c
                    const SNetPlayerTableEntry *p =
                        *(const SNetPlayerTableEntry * const *)((char *)table + 0x08);
                                                        // 00407f6f MOV EAX,[EDI+8] DEREFERENCES the
                                                        // pPlayers pointer (CMP EDX,[EAX] walks from it)
                    for (int32_t i = 0; i < n; i++)    // 0x00407f72..7c
                        if (p[i].dpid == want) { idx = i; break; }  // 0x00407f74 JZ f80
                }
                LeaveCriticalSection(cs);              // 0x00407f80/f8a CALL [0x600618]
                if (idx == 0)                          // 0x00407f93 TEST / 0x00407f95 JNZ
                    RE_RemovePlayerByDPID(table, (const uint32_t *)(pBody + 8)); // f97..a1
            }
            return 1;                                  // 0x00407fa6
        }
        if (dwOpcode == 0x31) {                        // 0x00407fb2
            RE_NotifySessionLost(table);               // 0x00407fba CALL 0x004131f0
            return 0;                                  // 0x00407fbf XOR EAX
        }
        return 0;                                      // 0x00407fbf
    }

    if (dwOpcode == 3) {                               // 0x00407e6a
        if (*(const uint32_t *)(pBody + 4) == 1) {     // 0x00407e73
            RE_AddPlayerToTable(                       // 0x00407e8a CALL 0x00412f40
                table, (uint32_t *)(pBody + 0x8),      // 00407e83 ADD EAX,0x8 (EAX = pBody @00407e6f)
                (char *)(uintptr_t)*(const uint32_t *)(pBody + 0x20));
                                                        // 00407e7d PUSH ECX = value at pBody+0x20
            RE_BroadcastFullTableIfHost(table);        // 0x00407e91 CALL 0x00413210
        }
        return 1;                                      // 0x00407e96 / 0x00407fa6
    }
    if (dwOpcode == 5) {                               // 0x00407ea2
        if (*(const uint32_t *)(pBody + 4) == 1) {     // 0x00407eb0
            EnterCriticalSection(cs);                  // 0x00407ec0
            int32_t idx = -1;
            int32_t n = *(const int32_t *)((char *)table + 0x10); // 0x00407ec6
            if (n > 0) {                               // 0x00407ecd JLE 0x00407ee9
                const uint32_t want = *(const uint32_t *)(pBody + 8); // 0x00407ed3
                const SNetPlayerTableEntry *p =
                    *(const SNetPlayerTableEntry * const *)((char *)table + 0x08);
                                                        // 00407ed6 MOV EAX,[EDI+8] DEREFERENCES the
                                                        // pPlayers pointer (CMP EDX,[EAX] walks from it)
                for (int32_t i = 0; i < n; i++)        // 0x00407ed9..e7
                    if (p[i].dpid == want) { idx = i; break; } // 0x00407edb JZ 0x00407fc8
            }
            LeaveCriticalSection(cs);                  // 0x00407fc9 (found) / 0x00407eea
            RE_PurgeQueuesForPlayerSlot(transport, idx); // 0x00407ef6 CALL 0x00412070
            RE_RemovePlayerByDPID(table, (const uint32_t *)(pBody + 8)); // 0x00407f05
            RE_BroadcastFullTableIfHost(table);        // 0x00407f0c
        }
        return 1;                                      // 0x00407f11 / 0x00407fa6
    }
    if (dwOpcode == 0x31) {                            // 0x00407f1d
        RE_NotifySessionLost(table);                   // 0x00407f2b CALL 0x004131f0
        RE_BroadcastFullTableIfHost(table);            // 0x00407f32 CALL 0x00413210
        return 1;                                      // 0x00407f37
    }
    return 0;                                          // 0x00407fbf
}

// 0x004081b0 (fptr_0053b170 e1; asm 004081b0..004081ca whole, THIS session):
// tail-forward to the world-sync manager: CALL 0x00401700 with
// ECX = g_NetSession_574644[+0x84], args (dwOpcode, pBody). Return value =
// the callee's (EAX not touched after the CALL).
uint32_t __attribute__((thiscall)) NetPacketHandler_ForwardToSyncManager_004081b0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo;
    // [0x00574644] holds a CNetWorldSyncManager* (globals.h type); the CALL's
    // ECX receiver is the pointer stored at that object's +0x84 (0x004081be).
    char *holder = (char *)(uintptr_t)g_NetSession_574644; // 0x004081b0 MOV EAX,[0x574644]
    void *syncMgr = *(void **)(holder + 0x84);         // 0x004081be MOV ECX,[EAX+0x84]
    return (uint32_t)RE_HandleIncomingPacket(syncMgr, dwOpcode, pBody); // 0x004081c5
}

// 0x004083f0 (fptr_0053b198 e1; asm 004083f0..00408427 whole, THIS session):
// no opcode gate: payload { BYTE idx, u32 x at pBody+1, u32 y at pBody+5 }
// (UNALIGNED dword reads 0x004083f7/fd) stored at g_RemotePlayerPos_573c40
// [idx*2] and [idx*2+1] (0x00408411/18 MOV [ECX*8+0x573c40/44]). Return 1.
// (The dword stores keep the float payload bit-exact; the table is the float
// pair array g_RemotePlayerPos_573c40 in globals.h.)
uint32_t __attribute__((thiscall)) NetPacketHandler_StoreRemotePlayerPos_004083f0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    uint32_t x, y;
    memcpy(&x, pBody + 1, 4);                          // 0x004083f7 MOV ECX,[EAX+0x1]
    memcpy(&y, pBody + 5, 4);                          // 0x004083fa MOV EDX,[EAX+0x5]
    uint32_t idx = pBody[0];                           // 0x00408403 MOV CL,[EAX] (CL only)
    *(uint32_t *)((char *)0x00573c40u + idx * 8u) = x; // 0x00408411
    *(uint32_t *)((char *)0x00573c44u + idx * 8u) = y; // 0x00408418
    return 1;                                          // 0x0040841f
}

// 0x004086e0 (fptr_0053b1c0 e1; asm 004086e0..00408739 whole, THIS session):
// entity state packet: key = pBody[0] (0x004086e6); 0 -> return 0 (JZ 0x00408724).
// session = g_NetSession_574644; hash at session+0x44: bucketCount @+0x44,
// buckets @+0x48, mask @+0x4c (0x004086f2..709: idx = key & mask, else
// key % bucketCount via DIV - a DIV-by-0 fault when mask==0 and count==0,
// mirrored by C '/'), node chain on +8, value at +4. Value 0 -> return 0;
// else CGameEntity_ApplyReceivedStatePacket(entity, pBody) (0x00408732) and
// return that result.
uint32_t __attribute__((thiscall)) NetPacketHandler_ApplyStateToEntity_004086e0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    uint32_t key = *(const uint32_t *)pBody;           // 0x004086e6 MOV ECX,[EDI]
    if (key == 0)
        return 0;                                      // 0x004086ea JZ / 0x00408724
    CNetSession *session = (CNetSession *)(uintptr_t)g_NetSession_574644; // 0x004086ec
    uint32_t mask = *(const uint32_t *)((char *)session + 0x4c); // 0x004086f2
    uint32_t idx;
    if (mask != 0) {                                   // 0x004086f5 TEST
        idx = key & mask;                              // 0x004086fb AND EDX,EAX
    } else {
        idx = key % *(const uint32_t *)((char *)session + 0x44); // 0x00408703 DIV
    }
    void *node = *(void **)(*(char **)((char *)session + 0x48) + idx * 4); // 0x00408706/09
    while (node != NULL && *(uint32_t *)node != key)   // 0x00408710..19 chain walk
        node = *(void **)((char *)node + 8);
    if (node == NULL)
        return 0;                                      // 0x0040871d/0x00408724
    void *entity = *(void **)((char *)node + 4);       // 0x0040871f MOV EAX,[EAX+4]
    if (entity == NULL)
        return 0;                                      // 0x00408726 JZ -> 0x0040872a
    return (uint32_t)RE_ApplyReceivedStatePacket(entity, pBody); // 0x00408732
}

// 0x00408a80 (fptr_0053b210 e1; asm 00408a80..00408a85 whole, THIS session):
// TWO instructions: MOV EAX,1; RET 0x14 - accept everything, no effect.
uint32_t __attribute__((thiscall)) NetPacketHandler_AlwaysAccept_00408a80(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode; (void)pBody;
    return 1;                                          // 0x00408a80 MOV EAX,1
}

// ---------------------------------------------------------------------------
// 128-fix-13a batch B2 (session 327): ten more slots, bodies read IN FULL from
// asm.py dumps THIS session. Same HandlePacket/PostSendHook arg shape.
// ---------------------------------------------------------------------------
#define RE_SetPlayerName_412ad0 \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t, const char *), 0x00412ad0)
#define RE_SetPlayerSlotBothFields_412da0 \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, int32_t, const uint32_t *), 0x00412da0)
#define RE_ReallocateAndCopySlots_413460 \
    RE_FUNC(int32_t (__attribute__((thiscall)) *)(void *, const SNetPlayerTableEntry *, int32_t, uint32_t), 0x00413460) // RET 0xC (net_transport.cpp:53 twin)
#define RE_SetPlayerReady_41dbe0 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, int32_t), 0x0041dbe0)
#define RE_StartBattle_41dda0 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x0041dda0)
#define RE_AppendStatusDialogText_41d860 \
    RE_FUNC(void (__cdecl *)(void *, const char *, ...), 0x0041d860) // cdecl varargs, d3dapp.cpp:4132 twin (2-push + ADD ESP,8 sites)
#define SoundSetChannelPos \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t, float, float, float, int32_t), 0x005223c0) // RET 0x14 (explore.cpp:1177 twin)
#define WireOpcode(idx) ((uint32_t)(uint8_t)g_abyWireOpcodeTable_573d3c[idx])

// 0x0040c2b0 (fptr_0053b3c8 e1; 0040c2b0..b8 whole): self[+0x10]=1; return 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_SetFlag10_0040c2b0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode; (void)pBody;
    *(uint32_t *)((char *)self + 0x10) = 1;            // 0x0040c2b5
    return 1;                                          // 0x0040c2b0/2b8
}

// 0x0040c7f0 (fptr_0053b3f0 e4 = PostSendHook; 0040c7f0..0040c801 whole):
// pBody[+4] (the send record) := the dword at +0x10 of the object pointed to
// by *g_NetMessageQueueMapPtr (queue-map count stamped into the sent record).
void __attribute__((thiscall)) NetPacketHandler_PostSendStampQueueCount_0040c7f0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    void *map = *(void **)(uintptr_t)g_NetMessageQueueMapPtr; // 0x0040c7f0/7f5
    *(uint32_t *)(pBody + 4) = *(uint32_t *)((char *)map + 0x10); // 0x0040c7fb/fe
}

// 0x0040e410 (fptr_0053b4f8 e1; 0040e410..0040e48b whole): frame-handler switch.
// sel = pBody[0] dword.
//  sel==0: if g_frameHandler_5b89b0 != 0x00426580 -> 1 (0x0040e424..2b);
//          else if g_DWord_544ea8 != 0 -> frameHandler := 0x004266c0, 1 (e437);
//          else DestroyWindow(g_D3DAppHwnd), 1 (e449..56; IAT 0x006006cc =
//          DestroyWindow, resolved from original/strat.exe .idata THIS session).
//  sel==1: if frameHandler == 0x00426580 -> [0x00574b40]=1 (e477); 1 either way.
//  else: 0 (0x0040e489).
// The two 0x004265xx function pointers are compared/stored as VALUES only (nothing here
// calls them). The PROXY build keeps the raw VAs exactly like the original image bytes;
// in the STANDALONE exe (M127g-3) the bodies are rebuilt in src/game/menu.cpp and the
// sites below use (void *)&Menu_FrameStep_00426580 / 004266c0 so the compare matches the
// pointer values the menu.cpp stores install.
#ifdef STRAT_STANDALONE
extern "C" void Menu_FrameStep_00426580(void);   // src/game/menu.cpp (M127g-3)
extern "C" void Menu_FrameStep_004266c0(void);   // src/game/menu.cpp (M127g-3)
#endif
uint32_t __attribute__((thiscall)) NetPacketHandler_FrameHandlerSwitch_0040e410(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    uint32_t sel = *(const uint32_t *)pBody;           // 0x0040e410/414
    if (sel == 0) {                                    // 0x0040e416
#ifdef STRAT_STANDALONE
        if (g_frameHandler_5b89b0 != (void *)&Menu_FrameStep_00426580) // 0x0040e41a
#else
        if (g_frameHandler_5b89b0 != (void *)0x00426580u) // 0x0040e41a
#endif
            return 1;
        if (g_DWord_544ea8 != 0) {                     // 0x0040e42e
#ifdef STRAT_STANDALONE
            g_frameHandler_5b89b0 = (void *)&Menu_FrameStep_004266c0; // 0x0040e437
#else
            g_frameHandler_5b89b0 = (void *)0x004266c0u; // 0x0040e437
#endif
            return 1;
        }
        DestroyWindow(g_D3DAppHwnd);                   // 0x0040e449..50
        return 1;                                      // 0x0040e456
    }
    if (sel == 1) {                                    // 0x0040e45e
#ifdef STRAT_STANDALONE
        if (g_frameHandler_5b89b0 == (void *)&Menu_FrameStep_00426580) { // 0x0040e463
#else
        if (g_frameHandler_5b89b0 == (void *)0x00426580u) { // 0x0040e463
#endif
            *(uint32_t *)0x00574b40u = 1;              // 0x0040e477
        }
        return 1;                                      // 0x0040e46f / 0x0040e481
    }
    return 0;                                          // 0x0040e489
}

// 0x0040d5e0 (fptr_0053b468 e1; 0040d5e0..0040d61d whole): battle-start packet.
// byte0 == 0xFF -> CNetWorldSyncManager_StartBattle([0x574644], byte1 zero-ext
// (XOR EAX; MOV AL) at 0x0040d5ea). Else SetPlayerReady([0x574644],
// MOVSX byte0, byte1 zero-ext) (0x0040d60e MOVSX EAX,AL / PUSH EDX byte1 /
// PUSH EAX -> (nPlayerSlot, bNotReady)). Return 1 both paths.
uint32_t __attribute__((thiscall)) NetPacketHandler_SetReadyOrStartBattle_0040d5e0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    char *facade = (char *)(uintptr_t)g_NetSession_574644; // 0x0040d5ef/0x0040d608
    if (pBody[0] == 0xFF) {                            // 0x0040d5e6 CMP AL,0xff
        RE_StartBattle_41dda0(facade, (int32_t)pBody[1]); // 0x0040d5ec..f6
        return 1;                                      // 0x0040d5fb
    }
    RE_SetPlayerReady_41dbe0(facade, (int32_t)(int8_t)pBody[0], (int32_t)pBody[1]); // d60e..13
    return 1;                                          // 0x0040d618
}

// 0x0040ede0 (fptr_0053b588 e1; 0040ede0..0040ee23 whole): sync slot flags.
// a = MOVSX-ish SIGNED byte pBody[0] (0x0040edeb MOV DL; 0x0040eded TEST /
// 0x0040edef JGE signed). If a < 0: self[+0x24] = 1 (0x0040edf1). Else if
// pBody[1] != 0: self[+0x10 + a*4] = 1 (0x0040ee0d..10). In BOTH paths (second
// read at 0x0040ee14): self[+0x20] = (pBody[1] == 0 ? 1 : 0) (SETZ 0x0040ee1b).
// Return 1 (EAX set at 0x0040ede6).
uint32_t __attribute__((thiscall)) NetPacketHandler_SetSyncSlotFlag_0040ede0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    int8_t a = (int8_t)pBody[0];                       // 0x0040edeb DL
    if (a < 0) {                                       // 0x0040edef JGE 0x0040ee06
        *(uint32_t *)((char *)self + 0x24) = 1;        // 0x0040edf1
    } else if (pBody[1] != 0) {                        // 0x0040ee0b JZ 0x0040ee14
        *(uint32_t *)((char *)self + 0x10 + (uint32_t)(int32_t)a * 4u) = 1; // 0x0040ee10
    }
    *(uint32_t *)((char *)self + 0x20) = (pBody[1] == 0) ? 1u : 0u; // 0x0040ee14..1e
    return 1;                                          // 0x0040ede6
}

// 0x0040eb00 (fptr_0053b560 e1; 0040eb00..0040eb66 whole): session state text.
// [0x574644][+0x2c] := pBody[0] dword (0x0040eb0a..0c); switch of the STORED
// value: 1 -> AppendStatusDialogText(session, str 0x541608), 2 -> str 0x5415e8,
// 3 -> str 0x5415d4 (0x0040eb1d..59; cdecl 2-push + ADD ESP,8 shape), other:
// nothing. Return 1 on every path (0x0040eb61).
uint32_t __attribute__((thiscall)) NetPacketHandler_SessionStateSendText_0040eb00(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    char *facade = (char *)(uintptr_t)g_NetSession_574644; // 0x0040eb04
    *(uint32_t *)(facade + 0x2c) = *(const uint32_t *)pBody;   // 0x0040eb0c
    uint32_t st = *(uint32_t *)(facade + 0x2c);        // 0x0040eb15 (re-read)
    if (st == 1)
        RE_AppendStatusDialogText_41d860(facade, (const char *)0x00541608u); // e23
    else if (st == 2)
        RE_AppendStatusDialogText_41d860(facade, (const char *)0x005415e8u); // e3e
    else if (st == 3)
        RE_AppendStatusDialogText_41d860(facade, (const char *)0x005415d4u); // e59
    return 1;                                          // 0x0040eb61
}

// 0x0040c040 (fptr_0053b3a0 e1; 0040c040..5c whole): pure forwarder -
// CNetKeepAliveTimer_OnReceiveKeepAlivePing (0x00407450, RE_REPLACEd in THIS
// file) with this = transport+0x54, args (transport, pDpidFrom, dwOpcode,
// pBody) exactly like the original PUSH order; returns the callee value.
uint32_t __attribute__((thiscall)) NetPacketHandler_ForwardKeepAlive_0040c040(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)pDpidTo;
    return (uint32_t)CNetKeepAliveTimer_OnReceiveKeepAlivePing(
        (CNetKeepAliveTimer *)((char *)transport + 0x54),  // 0x0040c054 LEA ECX,[EAX+0x54]
        transport, pDpidFrom, (int)(uintptr_t)dwOpcode, (int)(uintptr_t)pBody);
}

// 0x0040d150 (fptr_0053b440 e1; 0040d150..0040d260 whole): three high-water
// gates, each lazy-initialising the wire opcode table first:
//  opcode == wire[7]: if pBody[0] < self[+0x10] -> 1 (0x0040d17e..80 JNC);
//      self[+0x10] = pBody[0]; CNetPlayerTable_ReallocateAndCopySlots
//      (transport+4, pSrc = pBody+8, nNewSlotCount = word[pBody+4] ZERO-ext
//      (XOR; MOV DX), nNewPlayerCount = word[pBody+6] ZERO-ext) (3 pushes
//      0x0040d19b..a4, callee RET 0xC) -> its value.
//  opcode == wire[6]: idx = MOVSX byte[pBody+4]; slot = self + 0x14 + idx*4;
//      if pBody[0] < [slot] -> 1; [slot] = pBody[0]; CNetPlayerTable_SetPlayerName
//      (transport+4, MOVSX byte[pBody+4], pBody+5) -> its value.
//  opcode == wire[5]: same with slot self + 0x24 + idx*4 and
//      CNetPlayerTable_SetPlayerSlotBothFields(transport+4, MOVSX idx, pBody+5).
//  other opcode: 0 (0x0040d25c).
uint32_t __attribute__((thiscall)) NetPacketHandler_PlayerHighWaterGates_0040d150(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)pDpidFrom; (void)pDpidTo;
    char *me = (char *)self;
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040d156..5d
    if (dwOpcode == WireOpcode(0x7)) {                 // 0x0040d16e..73
        uint32_t v = *(const uint32_t *)pBody;         // 0x0040d17c
        uint32_t stored = *(const uint32_t *)(me + 0x10); // 0x0040d179
        if (v < stored)                                // 0x0040d180 JNC (st < v) -> store
            return 1;                                  // 0x0040d182..89
        *(uint32_t *)(me + 0x10) = v;                  // 0x0040d18e
        // 0x0040d18c/191: XOR then MOV DX (zero-extended words); pushes at
        // d19b..a4: EDX(+6) rightmost, ECX(+4), EAX(pBody+8) leftmost.
        return (uint32_t)RE_ReallocateAndCopySlots_413460(  // 0x0040d1a8 (value returned)
            (char *)transport + 4,                     // 0x0040d1a5 LEA ECX,[EDX+4] EDX=a1
            (const SNetPlayerTableEntry *)(pBody + 8), // 0x0040d1a0 ADD EAX,8
            (int32_t)*(const uint16_t *)(pBody + 4),   // 0x0040d195 MOV CX,[EAX+4]
            (uint32_t)*(const uint16_t *)(pBody + 6)); // 0x0040d191 MOV DX,[EAX+6]
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040d1b2..bb
    if (dwOpcode == WireOpcode(0x6)) {                 // 0x0040d1c8..cd
        int32_t idx = (int8_t)pBody[4];                // 0x0040d1d3 MOVSX
        uint32_t *slot = (uint32_t *)(me + 0x14 + (uint32_t)idx * 4u); // 0x0040d1d7
        uint32_t v = *(const uint32_t *)pBody;         // 0x0040d1db
        if (v < *slot) return 1;                       // 0x0040d1df JNC->store; here less
        *slot = v;                                     // 0x0040d1eb
        return (uint32_t)RE_SetPlayerName_412ad0(      // 0x0040d1fd
            (char *)transport + 4, idx, (const char *)pBody + 5); // ECX=a1+4 at d1fa
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040d207..10
    if (dwOpcode == WireOpcode(0x5)) {                 // 0x0040d21d..22
        int32_t idx = (int8_t)pBody[4];                // 0x0040d228 MOVSX
        uint32_t *slot = (uint32_t *)(me + 0x24 + (uint32_t)idx * 4u); // 0x0040d22e
        uint32_t v = *(const uint32_t *)pBody;         // 0x0040d22c
        if (v < *slot) return 1;                       // 0x0040d234
        *slot = v;                                     // 0x0040d240
        return (uint32_t)RE_SetPlayerSlotBothFields_412da0( // 0x0040d252
            (char *)transport + 4,                     // 0x0040d249 ADD ECX,4 (ECX=a1)
            idx,                                       // 0x0040d24c MOVSX (re-read)
            (const uint32_t *)(pBody + 5));            // 0x0040d246 LEA EDX,[EAX+5]
    }
    return 0;                                          // 0x0040d25c
}

// 0x0040e800 (fptr_0053b538 e1; 0040e800..26 whole): positional sound cue.
// SoundSetChannelPos(g_SoundMgr_5b78c8, ch, x, y, z, 1) with the original
// PUSH order at 0x0040e80a..1b: flag=1, z=[pBody+0xa] dword bits, y=[pBody+6],
// x=[pBody+2], ch = EAX where 0x0040e817 `MOV AX,word ptr [EAX]` replaced only
// the LOW 16 bits of EAX - EAX then held the pBody POINTER (0x0040e800), so
// ch = (pBody & 0xFFFF0000) | word[pBody], quirk included. Return 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_PlaySoundPosPayload_0040e800(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    // 0x0040e804..21: PUSH order (last pushed = first arg):
    //   PUSH 1        -> flag
    //   PUSH [pBody+0xa] -> z dword bits
    //   PUSH [pBody+6]   -> y
    //   PUSH [pBody+2]   -> x
    //   PUSH EAX (MOV AX,word[pBody] over the EAX=pBody pointer) -> channelIdx
    uint32_t pBodyU = (uint32_t)(uintptr_t)pBody;
    uint32_t ch = (pBodyU & ~0xFFFFu) | *(const uint16_t *)pBody; // 0x0040e817 MOV AX
    float x, y, z;
    memcpy(&x, pBody + 0x2, 4);                        // 0x0040e814
    memcpy(&y, pBody + 0x6, 4);                        // 0x0040e810
    memcpy(&z, pBody + 0xa, 4);                        // 0x0040e80c
    SoundSetChannelPos(g_SoundMgr_5b78c8, (int32_t)ch, x, y, z, 1); // CALL 0x005223c0
    return 1;                                          // 0x0040e821
}

// 0x0040b7f0 (fptr_0053b350 e1; 0040b7f0..0040b8cb whole incl. the grow block
// 0040b822..79 and append tail 0040b8a6..c4): append-to-CDynArray packet.
// pBody[0] dword must be 3, 4 or 5 (0x0040b7fa..07) else 0. EBX = self[+0x10]
// = CDynArray* (containers.h layout), NULL -> 0.
// If nCount == nCapacity (0x0040b828): grow: newElems = nCapacity + nGrowBy;
// crt_realloc(pData, nElemSize*newElems) (0x0040b840 CALL 0x005231c0, args
// (oldPtr=[EBX], bytes=EDI)); NULL -> return 0 (0x0040b84e..52); pData = new;
// nCapacity += nGrowBy; if bZeroInit: zero the (newBytes-oldBytes) tail at
// new+oldBytes (0x0040b869..7f REP STOSD/MOVSB, EAX=0).
// The 0x0040b880 block computes EAX = nCount - ESI with ESI = nCount read at
// 0x0040b822 (nothing writes +0x04 in between) => ALWAYS 0 -> JLE 0x0040b8a6,
// i.e. the move block 0x0040b895..a3 is dead on every path (mirrored by the
// early skip, NOT by inventing a check).
// Then (0x0040b8a6..b9): copy nElemSize bytes from pBody ITSELF (ESI =
// [ESP+0x24] = arg5, the payload's leading bytes) to pData + nCount*nElemSize
// (dwords then <4 tail bytes); nCount++ (0x0040b8bb..c1); return 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_AppendDynArrayElement_0040b7f0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    uint32_t sel = *(const uint32_t *)pBody;           // 0x0040b7f0/7f7
    if (!(sel == 3 || sel == 4 || sel == 5))           // 0x0040b7fa..07
        return 0;                                      // 0x0040b809..0f
    CDynArray *arr = *(CDynArray **)((char *)self + 0x10); // 0x0040b812
    if (arr == NULL)
        return 0;                                      // 0x0040b817->b819
    int32_t oldCount = arr->nCount;                    // 0x0040b822 ESI
    if (arr->nCount == arr->nCapacity) {               // 0x0040b828 JNZ -> append
        int32_t newElems = arr->nCapacity + arr->nGrowBy;  // 0x0040b82c..32
        int32_t oldBytes = arr->nElemSize * arr->nCapacity; // 0x0040b834..39 EBP
        int32_t newBytes = arr->nElemSize * newElems;       // 0x0040b836 EDI
        void *np = crt_realloc(arr->pData, (size_t)newBytes); // 0x0040b840 CALL 0x005231c0
        if (np == NULL)
            return 0;                                  // 0x0040b84c->b84e
        arr->pData = np;                               // 0x0040b863
        arr->nCapacity += arr->nGrowBy;                // 0x0040b855..64
        if (arr->bZeroInit != 0)                       // 0x0040b85d..67 JZ -> append
            memset((char *)np + oldBytes, 0, (size_t)(newBytes - oldBytes)); // b869..7f
    }
    // dead-by-construction block 0x0040b880..a3: EAX = arr->nCount - oldCount = 0
    // on EVERY path into b880 (nothing writes +0x04 between 0x0040b822 and the
    // JLE at 0x0040b893), so it never runs; noted, not mirrored with a fake test.
    char *dst = (char *)arr->pData + (uint32_t)oldCount * (uint32_t)arr->nElemSize; // b880..8a
    memcpy(dst, pBody, (size_t)arr->nElemSize);        // 0x0040b8a6..b9 REP MOVSD/MOVSB
    arr->nCount = oldCount + 1;                        // 0x0040b8bb..c1
    return 1;                                          // 0x0040b8c5
}

// ---------------------------------------------------------------------------
// 128-fix-13a batch B3 (session 327): three more (140/150 slots).
// ---------------------------------------------------------------------------
#define RE_InvalidateStatusPanel_47e960 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, int32_t), 0x0047e960) // CHudManager_InvalidateStatusPanelIfMode, world.cpp:10625

// 0x004096a0 (fptr_0053b298 e1 = CNetFileTransferManager::HandlePacket;
// 004096a0..0x00409812 whole, THIS session): wire-opcode dispatcher over the
// three already-rebuilt receive handlers (same file), plus an INLINE
// wire[0x33] chunk-progress path:
//  wire[0x32]: OnReceiveFileHeader_32(self, transport, pDpidFrom, pBody) -> its value.
//  wire[0x33]: id = pBody[0]; arr = self->transfers; scan arr->pData + 4
//      stride 0x78 (arr->nCount times) for [rec+4] == id (0x00409722..37);
//      not found (EAX=-1) -> 0 (0x0040980c: pops, XOR EAX, RET 0x14).
//      entry = (arr && idx < arr->nCount) ? arr->pData + idx*nElemSize : 0
//      (0x00409742..5b); entry==0 -> 0. If byte[pBody+4]==0:
//      CNetFileXfer_CloseAndRemoveTransfer(self, idx, 0) (CALL 0x0040a6d0,
//      rebuilt in this file) and return 1; else entry[+0x64]-- and if the
//      result is 0: entry[+0x4c] = 0xfffffffe (0x00409782..92); return 1.
//  wire[0x34]: OnReceiveFileChunk_34(self, transport, pBody) -> its value.
//  wire[0x35]: OnReceiveFileComplete_35(self, transport, pDpidFrom, pBody) -> its value.
//  other: 0.
uint32_t __attribute__((thiscall)) NetPacketHandler_FileTransferPacket_004096a0(
    CNetFileTransferManager *self, CNetSession *transport, const uint32_t *pDpidFrom,
    const uint32_t *pDpidTo, uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)pDpidTo;
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x004096a8..af
    if (dwOpcode == WireOpcode(0x32))                  // 0x004096c0..c5
        return (uint32_t)CNetFileTransferManager_OnReceiveFileHeader_32(
            self, transport, pDpidFrom, (const SNetFileHeaderPkt *)pBody); // 0x004096d8

    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x004096e4..ed
    if (dwOpcode == WireOpcode(0x33)) {                // 0x004096f9..fe
        const CDynArray *arr = self->transfers;        // 0x00409708 [EBP+0x10]
        uint32_t id = *(const uint32_t *)pBody;        // 0x0040970d MOV EDI,[EBX]
        int32_t idx = -1;                              // 0x00409737 OR EAX,-1 (miss)
        // nCount/pData read as 0 when arr == NULL (0x00409716/0x0040971c).
        if (arr != NULL) {
            const uint8_t *rec = (const uint8_t *)arr->pData + 4;  // 0x00409728 ADD ECX,4
            for (int32_t i = 0; i < arr->nCount; i++, rec += 0x78) // 0x0040972b..35
                if (*(const uint32_t *)rec == id) { idx = i; break; } // 0x0040972d JZ
        }
        if (idx < 0)                                   // 0x0040973a..3c JL -> 0
            return 0;                                  // 0x0040980c (XOR EAX)
        uint8_t *entry = NULL;                         // 0x00409742..51
        if (arr != NULL && idx < arr->nCount)
            entry = (uint8_t *)arr->pData + (uint32_t)arr->nElemSize * (uint32_t)idx; // 00409753..5b
        if (entry == NULL)
            return 0;                                  // 0x0040975f JZ -> 0x0040980c
        if (pBody[4] == 0) {                           // 0x00409768 TEST DL
            CNetFileXfer_CloseAndRemoveTransfer(self, idx, 0); // 0x00409771 CALL 0x0040a6d0
            return 1;                                  // 0x00409776
        }
        uint32_t *pEnd = (uint32_t *)(entry + 0x64);   // 0x00409782
        if ((--*pEnd) == 0)                            // 0x00409785..89
            *(uint32_t *)(entry + 0x4c) = 0xfffffffeu; // 0x0040978b
        return 1;                                      // 0x00409792
    }

    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040979e..a7
    if (dwOpcode == WireOpcode(0x34))                  // 0x004097b4..b9
        return (uint32_t)CNetFileTransferManager_OnReceiveFileChunk_34(
            self, transport, pBody);                   // 0x004097c7 CALL 0x0040a170

    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x004097d3..dc
    if (dwOpcode == WireOpcode(0x35))                  // 0x004097e8..ed
        return (uint32_t)CNetFileTransferManager_OnReceiveFileComplete_35(
            self, transport, pDpidFrom, (const SNetFileReplyPkt *)pBody); // 0x00409800
    return 0;                                          // 0x0040980c
}

// 0x0040b140 (fptr_0053b310 e1; 0040b140..0040b217 whole, THIS session):
// high-water record handler on a fixed-slot object (self fields raw):
//  wire[0x37] gate (0x0040b161): v = pBody[0]; if (v <= self[+0x18]) return 1
//      (0x0040b173 JBE); copy 3 dwords pBody[0..+8] -> self+0x1c/+0x20/+0x24
//      (0x0040b17b..8b), self[+0x18] = v (b190); return 1.
//  wire[0x38] gate (0x0040b1b3): idx = byte[pBody+4] (b1c4, zero-ext AL);
//      dpid = *pDpidFrom (b1c7); the original tests dpid==slot and
//      slot==dpid back to back (0x0040b1cd/b1d1 - SAME operands, the second
//      compare is redundant); on mismatch: self[+0x4c+idx*4]=0,
//      self[+0x3c+idx*4]=0, self[+0x2c+idx*4]=dpid (b1d5..dd).
//      v = pBody[0]; if (v <= self[+0x4c+idx*4]) return 1 (b1ec JBE); copy
//      0x82 bytes (REP MOVSD 0x20 + MOVSW, 0x0040b202..06) from pBody itself
//      to self + 0x5c + idx*130 (ECX=idx*65 SHL 6+; LEA EDI,[EBX+ECX*2+0x5c]);
//      self[+0x4c+idx*4] = v (b20b); return 1 (b211).
//  other opcode: 1 (0x0040b20f is the single shared tail).
uint32_t __attribute__((thiscall)) NetPacketHandler_RecordHighWater_0040b140(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)transport; (void)pDpidTo;
    char *me = (char *)self;
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040b14c..50
    if (dwOpcode == WireOpcode(0x37)) {                // 0x0040b161..66
        uint32_t v = *(const uint32_t *)pBody;         // 0x0040b16f
        if (v <= *(const uint32_t *)(me + 0x18))       // 0x0040b173 JBE -> tail
            return 1;
        memcpy(me + 0x1c, pBody, 12);                  // 0x0040b17b..8b three dwords
        *(uint32_t *)(me + 0x18) = v;                  // 0x0040b190
        return 1;                                      // 0x0040b193
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040b19e..a6
    if (dwOpcode == WireOpcode(0x38)) {                // 0x0040b1b3..b8
        uint32_t idx = pBody[4];                       // 0x0040b1c4 MOV AL (zero-ext)
        uint32_t dpid = *pDpidFrom;                    // 0x0040b1c7 MOV ECX,[ECX]
        uint32_t *slotDpid = (uint32_t *)(me + 0x2c + idx * 4u);
        if (*slotDpid != dpid) {                       // 0x0040b1cd JZ; b1d1 dup-CMP
            *(uint32_t *)(me + 0x4c + idx * 4u) = 0;   // 0x0040b1d5
            *(uint32_t *)(me + 0x3c + idx * 4u) = 0;   // 0x0040b1d9
            *slotDpid = dpid;                          // 0x0040b1dd
        }
        uint32_t v = *(const uint32_t *)pBody;         // 0x0040b1e1
        uint32_t *slotSeq = (uint32_t *)(me + 0x4c + idx * 4u);
        if (v <= *slotSeq)                             // 0x0040b1ec JBE -> tail
            return 1;
        memcpy(me + 0x5c + idx * 130u, pBody, 0x82u);  // 0x0040b1f9..06 (0x20 dwords + word)
        *slotSeq = v;                                  // 0x0040b20b
    }
    return 1;                                          // 0x0040b211 (shared tail b20f)
}

// 0x0040d8c0 (fptr_0053b490 e1; 0040d8c0..0040d964 whole, THIS session):
// game-stats cell write. stats = g_GameStats_5bc4a8, NULL -> return 0
// (0x0040d8cb JZ -> d95f). Payload: b0=byte[0], b1=byte[1];
// dest = [stats+0x28] + 180*b0 + b1 (0x0040d8d5..f0: *5 then *9 then *4).
// Then IF g_HudState_5b6dfc != 0: CHudManager_InvalidateStatusPanelIfMode
// (hud, 2) (0x0040d8f2..f8, ECX already = hud state from d8ea).
//  wire[0x3c]: *(u32*)dest = dword[pBody+2] (0x0040d917..26); return 1.
//  wire[0x3d]: *(u32*)dest += dword[pBody+2] (0x0040d944..52); return 1.
//  other: 0 (0x0040d95f).
uint32_t __attribute__((thiscall)) NetPacketHandler_GameStatsCellWrite_0040d8c0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo;
    void *stats = g_GameStats_5bc4a8;                  // 0x0040d8c0
    if (stats == NULL)
        return 0;                                      // 0x0040d8cb JZ -> d95f
    uint32_t b0 = pBody[0], b1 = pBody[1];             // 0x0040d8d9/db
    char *dest = *(char **)((char *)stats + 0x28) + b1 + b0 * 180u; // d8e1..f0 (*5,*9,*4)
    if (g_HudState_5b6dfc != NULL)                     // 0x0040d8ea..f4
        RE_InvalidateStatusPanel_47e960(g_HudState_5b6dfc, 2); // 0x0040d8f8 CALL 0x0047e960
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040d8fd..06
    if (dwOpcode == WireOpcode(0x3c)) {                // 0x0040d917..1c
        *(uint32_t *)dest = *(const uint32_t *)(pBody + 2); // 0x0040d91e..26
        return 1;
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040d92e..37
    if (dwOpcode == WireOpcode(0x3d)) {                // 0x0040d944..49
        *(uint32_t *)dest += *(const uint32_t *)(pBody + 2); // 0x0040d94b..52
        return 1;
    }
    return 0;                                          // 0x0040d95f
}

// ---------------------------------------------------------------------------
// 128-fix-13a batch B4 (session 327): five more (145/150 slots).
// ---------------------------------------------------------------------------
#define RE_JumpgateApplyNetState_491c00 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const uint8_t *), 0x00491c00) // CJumpgateObject_ApplyNetStatePacket, world.cpp
#define RE_StaticEntityApplyNet_465e60 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, const uint8_t *), 0x00465e60) // StaticEntity_ApplyNetState, entities.cpp
#define RE_PoolGrow18_40e0f0 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, int32_t), 0x0040e0f0) // Net_PoolGrow18, net_sync.cpp:5396 twin

// session-id -> entity hash lookup shared by three handlers (0x004086e0,
// 0x0040a990, 0x0040bdd0): session = g_NetSession_574644; mask @+0x4c
// (key & mask) else key % count @+0x44 (DIV - fault when both 0); buckets @
// +0x48; node {+0 key, +4 value, +8 next}. NULL when absent.
static inline void *NetHandler_EntityByHash_(uint32_t key)
{
    CNetSession *session = (CNetSession *)(uintptr_t)g_NetSession_574644;
    uint32_t mask = *(const uint32_t *)((char *)session + 0x4c);
    uint32_t idx = (mask != 0) ? (key & mask)
                               : key % *(const uint32_t *)((char *)session + 0x44);
    void *node = *(void **)(*(char **)((char *)session + 0x48) + idx * 4);
    while (node != NULL && *(uint32_t *)node != key)
        node = *(void **)((char *)node + 8);
    if (node == NULL)
        return NULL;
    return *(void **)((char *)node + 4);
}

// 0x0040bdd0 (fptr_0053b378 e1; 0040bdd0..0040be29 whole, THIS session):
// jumpgate state: key = pBody[0] (0 if absent skips the lookup, JZ 0x0040be14);
// found -> CJumpgateObject_ApplyNetStatePacket(entity, pBody) (0x0040be1d CALL
// 0x00491c00); return 1 on EVERY path (0x0040be23).
uint32_t __attribute__((thiscall)) NetPacketHandler_JumpgateNetState_0040bdd0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    uint32_t key = *(const uint32_t *)pBody;           // 0x0040bdd6
    if (key != 0) {                                    // 0x0040bdd8 JZ 0x0040be14
        void *entity = NetHandler_EntityByHash_(key);  // 0x0040bddc..14
        if (entity != NULL)                            // 0x0040be16
            RE_JumpgateApplyNetState_491c00(entity, pBody); // 0x0040be1d
    }
    return 1;                                          // 0x0040be23
}

// 0x0040a990 (fptr_0053b2c0 e1; 0040a990..0040aa8c whole, THIS session):
//  wire[0x43] (0x0040a9ac): key=pBody[0]; found -> StaticEntity_ApplyNetState
//      (entity, pBody) (CALL 0x00465e60 at 0x0040aa02).
//  wire[0x44] (0x0040aa27): key=pBody[0]; found -> virtual call through the
//      ENTITY's OWN vtable slot +0x0c (0x0040aa82 CALL [EDX+0xc]) with
//      args (pBody+4, [pBody+0x10]) - the tick/state method of the entity
//      class; standalone slots are GCC thiscall (caller pops) = the typed
//      call below.
// Both paths (and misses) return 1 (0x0040aa07 / 0x0040aa85); an opcode that is
// neither wire[0x43] nor wire[0x44]: the 0x0040aa2c JNZ reaches 0x0040aa8f
// (POP EDI; 0x0040aa90 XOR EAX,EAX; POP ESI; RET 0x14) = return 0 (F9a audit
// A984m fix, asm verified this session).
uint32_t __attribute__((thiscall)) NetPacketHandler_EntityNetStateOrTick_0040a990(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo;
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040a996..9b
    if (dwOpcode == WireOpcode(0x43)) {                // 0x0040a9af..b1
        uint32_t key = *(const uint32_t *)pBody;       // 0x0040a9b7
        if (key != 0) {                                // 0x0040a9bb JZ 0x0040a9f5
            void *entity = NetHandler_EntityByHash_(key); // 0x0040a9bd..f5
            if (entity != NULL)                        // 0x0040a9f7
                RE_StaticEntityApplyNet_465e60(entity, pBody); // 0x0040aa02
        }
        return 1;                                      // 0x0040aa07
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040aa11..1a
    if (dwOpcode == WireOpcode(0x44)) {                // 0x0040aa27..2f
        uint32_t key = *(const uint32_t *)pBody;       // 0x0040aa32
        if (key != 0) {                                // 0x0040aa36 JZ 0x0040aa70
            void *entity = NetHandler_EntityByHash_(key); // 0x0040aa38..70
            if (entity != NULL) {                      // 0x0040aa72
                void *vtbl = *(void **)entity;         // 0x0040aa79 MOV EDX,[EAX]
                RE_FN_VAR(void (__attribute__((thiscall)) *)(void *, uint32_t *,
                        uint32_t), (char *)vtbl + 0xc)( // 0x0040aa82 CALL [EDX+0xc]
                    entity, (uint32_t *)(pBody + 4),  // 0x0040aa7b ADD EDI,4
                    *(const uint32_t *)(pBody + 0x10)); // 0x0040aa76 [EDI+0x10]
            }
        }
        return 1;                                      // 0x0040aa85 (every arm inside the block lands here: JZ 0x0040aa74 from the entity NULL test, fall-through after the slot-0xc call)
    }
    return 0;                                          // 0x0040aa2c JNZ 0x0040aa8f: POP EDI; 0x0040aa90 XOR EAX,EAX; POP ESI; RET 0x14
}

// 0x0040da30 (fptr_0053b4a8 e1; 0040da30..0040dace whole, THIS session): the
// SIBLING of 0x0040d8c0: stats = g_GameStats_5bc4a8 (NULL -> 0); cell =
// [stats+0x34] + 76*byte[0] + byte[1] (0x0040da50..56: *9, *2+base, *4);
// hud invalidate (g_HudState_5b6dfc, mode 2) same as d8c0; wire[0x3e] :=,
// wire[0x3f] += dword[pBody+2]; other opcode: 0 (0x0040dad1).
uint32_t __attribute__((thiscall)) NetPacketHandler_GameStatsCellWrite2_0040da30(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo;
    void *stats = g_GameStats_5bc4a8;                  // 0x0040da30
    if (stats == NULL)
        return 0;                                      // 0x0040da3b JZ -> dad1
    uint32_t b0 = pBody[0], b1 = pBody[1];             // 0x0040da47/4e
    char *dest = *(char **)((char *)stats + 0x34) + b1 + b0 * 76u; // da50..62
    if (g_HudState_5b6dfc != NULL)                     // 0x0040da5c..66
        RE_InvalidateStatusPanel_47e960(g_HudState_5b6dfc, 2); // 0x0040da6a
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040da6f..78
    if (dwOpcode == WireOpcode(0x3e)) {                // 0x0040da89..8e
        *(uint32_t *)dest = *(const uint32_t *)(pBody + 2); // 0x0040da90..93
        return 1;
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040daa0..a9
    if (dwOpcode == WireOpcode(0x3f)) {                // 0x0040dab6..bb
        *(uint32_t *)dest += *(const uint32_t *)(pBody + 2); // 0x0040dabd..c9
        return 1;
    }
    return 0;                                          // 0x0040dad1
}

// 0x0040de80 (fptr_0053b4d0 e1; 0040de80..0x0040deff whole, THIS session):
// queue a 5-dword packet record onto a pool-backed FIFO owned by self:
// pool header at self+0x1c {+0 freeHead, +4 growCount, +8..}:
//   node = [self+0x1c] if nonzero (0x0040de85..8d), else if [self+0x20]
//   (growCount) != 0: Net_PoolGrow18(self+0x1c, growCount) (0x0040de99 CALL
//   0x0040e0f0), else node = 0 (0x0040dea2).
//   node != 0 -> pop free list: [self+0x1c] = *node (0x0040dea6..aa), copy
//   5 dwords (0x14 bytes) from pBody into node (0x0040debb REP MOVSD ECX=5)
//   and node[+0x14] = 0 (0x0040debd).
// queue head/tail/count at self+0x10/+0x14/+0x18 (node link at node+0x14):
//   empty queue: head = tail = node (even when NULL - original stores 0).
//   else: [tail+0x14] = node; tail = node (0x0040dee7..ef).
//   count++ either way (0x0040ded5/de f2); return 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_PoolQueuePush_0040de80(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    char *me = (char *)self;
    char *node = *(char **)(me + 0x1c);                // 0x0040de85 free head
    if (node == NULL) {                                // 0x0040de8b JNZ dea6
        int32_t grow = *(int32_t *)(me + 0x20);        // 0x0040de8f [ESI+4]
        node = grow != 0 ? (char *)(uintptr_t)RE_PoolGrow18_40e0f0(me + 0x1c, grow)
                         : NULL;                       // 0x0040dea2 XOR
        if (node != NULL) {                            // 0x0040dea0 JNZ dea6
            node = *(char **)(me + 0x1c);              // 0x0040dea6 (re-read head)
        }
    }
    if (node != NULL) {                                // pop + copy; else 0x0040dec6
        *(char **)(me + 0x1c) = *(char **)node;        // 0x0040dea8/aa pool pop
        memcpy(node, pBody, 0x14);                     // 0x0040debb REP MOVSD x5
        *(uint32_t *)(node + 0x14) = 0;                // 0x0040debd
    } else {
        node = NULL;                                   // 0x0040dec6 (result 0)
    }
    if (*(void **)(me + 0x10) == NULL) {               // 0x0040dec8..cd JNZ
        *(char **)(me + 0x14) = node;                  // 0x0040ded2 (tail = node)
        *(char **)(me + 0x10) = node;                  // 0x0040dedf-order: head
    } else {
        char *tail = *(char **)(me + 0x14);            // 0x0040dee7
        *(char **)(tail + 0x14) = node;                // 0x0040deec
        *(char **)(me + 0x14) = node;                  // 0x0040deef
    }
    (*(uint32_t *)(me + 0x18))++;                      // 0x0040ded5../ def2..
    return 1;                                          // 0x0040dedc / 0x0040def9
}

// 0x0040f1e0 (fptr_0053b5b0 e1; 0040f1e0..0040f251 whole incl. the pack's
// head dump, THIS session): "battle state to status log".
// gate: [session+0xc] != 0 -> return 1 immediately (0x0040f1e8 JNZ f24c).
// Else: session+0xc..0x18 := pBody[0..3] (4 dwords, 0x0040f1f4..07);
// AppendStatusDialogText(session, 0x54167c, pBody[3]) (3 pushes, ADD ESP,0xC);
// sel = pBody[2] ? 0x541660 : 0x54166c (0x0040f224..2d);
// AppendStatusDialogText(session, 0x54163c, pBody[1], sel) (4 pushes,
// ADD ESP,0x10). Return 1. (session = [0x00574644], raw object.)
uint32_t __attribute__((thiscall)) NetPacketHandler_BattleStateToLog_0040f1e0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    char *session = (char *)(uintptr_t)g_NetSession_574644; // 0x0040f1e0
    if (*(uint32_t *)(session + 0xc) != 0)             // 0x0040f1e8 JNZ -> f24c
        return 1;
    const uint32_t *src = (const uint32_t *)pBody;     // 0x0040f1ee ESI=a5
    memcpy(session + 0xc, src, 0x10);                  // 0x0040f1f2..07 four dwords
    RE_AppendStatusDialogText_41d860(session, (const char *)0x0054167cu, src[3]); // f112..19
    const char *sel = (src[2] != 0) ? (const char *)0x00541660u
                                    : (const char *)0x0054166cu; // f224..2d
    RE_AppendStatusDialogText_41d860(session, (const char *)0x0054163cu, src[1], sel); // f23b..43
    return 1;                                          // 0x0040f24c
}

// ---------------------------------------------------------------------------
// 128-fix-13a batch B5 (session 327): the transform-queue receive handler.
// Every callee below is an existing RE_REPLACE twin in net_sync.cpp whose
// convention comes from its own documented RET n (0x00406a90 RET 4 at
// 0x00406ac2, 0x004070f0 RET 4, 0x0040c6d0 RET 4, 0x0040c720 fastcall RET 0,
// 0x0040c770 RET 8, 0x0040c810/0x0040c8b0/0x0040c990/0x0040c9a0 bare RET,
// 0x0040c950 RET 4) - the build's ABI checker verified all of them again.
// ---------------------------------------------------------------------------
#define RE_FindTransformQueue_4070f0 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint32_t), 0x004070f0) // CHashTable_FindTransformQueueByNetId
#define RE_Alloc20Zero10_40c810 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0040c810) // CFreeListPool_Alloc_0x20_ZeroOffset10
#define RE_InsertTransformQueue_40c950 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x0040c950) // CHashTable_InsertTransformQueue
#define RE_FindBySubIndex_40c770 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, void *, uint32_t), 0x0040c770) // CNetTransformList_FindBySubIndex
#define RE_CopyFromWire_40c6d0 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, const uint8_t *), 0x0040c6d0) // CNetTransformPacket_CopyFromWire
#define RE_FreeSubtree_406a90 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *), 0x00406a90) // CNetTransformBST_FreeSubtreeToPool
#define RE_Alloc7CRaw_40c9a0 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0040c9a0) // CFreeListPool_Alloc_0x7C_Raw
#define RE_InitBSTLinks_40c990 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0040c990) // CNetTransformNode_InitBSTLinks
#define RE_Alloc7CTransform_40c8b0 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *), 0x0040c8b0) // CFreeListPool_Alloc_0x7C_TransformNode
#define RE_InsertBSTByTs_40c720 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void **, void *), 0x0040c720) // CNetTransformBST_InsertNodeByTimestamp
#define RE_CHashTable_FindNodeByKey_403b90 \
    RE_FUNC(void *(__attribute__((thiscall)) *)(void *, uint32_t), 0x00403b90) // CHashTable_FindNodeByKey, net_sync.cpp:2762 (RET 4)
#define RE_FloatstoneApplyDamage_4646c0 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void *, float), 0x004646c0) // Floatstone_ApplyDamage, entities.cpp:543 (RET 8)

// 0x0040c4e0 (fptr_0053b3f0 e1 = HandlePacket of the transform-queue handler;
// 0040c4e0..0040c6c7 whole, THIS session; slot 0x0053b3f4). The packet
// reassembles a 0x0040c6d0-style wire record on the stack (0040c4f4..0040c51e
// store byte[0xc], byte[0xd], word[0xe], dword[0], dword[4] and the
// zero-extended byte[0x10] into E-0x78..E-0x69; the payload of that length is
// REP MOVSD/MOVSB'd from pBody+0x11 to E-0x6a = record+0xe, 0040c532..0040c547)
// and inserts it into the per-net-id transform queue of the sync manager
// g_NetMessageQueueMapPtr (0x00574120):
//   hash table = mgr+0x1c, free-list pools = mgr+4 (queue heads, 0x20 B) and
//   mgr+0x10 (transform nodes, 0x7C B).
// NOTE the original has NO upper bound on the payload length (a byte, so up to
// 255 into a 0x66-byte stack area - a 1998 stack overrun on oversized
// packets). It is mirrored WITHOUT adding a guard (repo rule: never invent a
// check that is not in the asm).
uint32_t __attribute__((thiscall)) NetPacketHandler_TransformQueueInsert_0040c4e0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    // ONE contiguous 0x78-byte block, the 1998 layout (F9a audit A984n fix,
    // asm verified this session): 0x0040c4e0 SUB ESP,0x7c, record base =
    // ESP0 + 4 (0x0040c5c7 LEA EAX,[ESP+0x14] with ESP = ESP0-0x10 after the
    // four PUSHes 0x0040c526..537 -> ESP0+4 = rec), payload dst 0x0040c538
    // LEA EDI,[ESP+0x22] (ESP = ESP0-0x10 with the PUSH EDI at 0x0040c537) =
    // ESP0+0x12 = rec+0xe, and the zeroed dwords at 0x0040c4ec/0x0040c4f0 are
    // ESP0+0x78/ESP0+0x74 = rec+0x74/rec+0x70 INSIDE this block (RE_CopyFromWire_
    // 40c6d0 reads the whole record, links included, from one buffer).
    uint8_t rec[0x78] = {0};                           // E-0x78..E-0x05. The original zeroes ONLY +0x70/+0x74 below and leaves E-0x67..E-0x09 (the gap past the copied payload) as stale stack bytes; we fill zeros instead (repo rule: a fixed named value for what the original leaves undefined).
    *(uint32_t *)(rec + 0x74) = 0;                     // 0x0040c4ec [ESP0+0x78]
    *(uint32_t *)(rec + 0x70) = 0;                     // 0x0040c4f0 [ESP0+0x74]
    uint32_t d0 = *(const uint32_t *)(pBody + 0);      // rec+4 (0x0040c501 MOV [ESP+0x8],ECX; EAX load 0x0040c4f7)
    uint32_t d4 = *(const uint32_t *)(pBody + 4);      // rec+8 (0x0040c4f9 MOV [ESP+0xc],EDX)
    uint32_t netId = *(const uint32_t *)(pBody + 8);   // 0x0040c527 MOV EBX,[EAX+8]
    rec[0] = pBody[0xc];                               // 0x0040c505 MOV CL,[EAX+0xc] / 0x0040c50d MOV [ESP+0x4],CL
    rec[1] = pBody[0xd];                               // 0x0040c516/0x0040c51e byte [E-0x77]
    rec[2] = pBody[0xe];                               // 0x0040c4f7/0x0040c508 word [E-0x76] <- DX word[pBody+0xe]
    rec[3] = pBody[0xf];                               //  (little-endian half)
    memcpy(rec + 4, &d0, 4);                           // 0x0040c501 [E-0x74] dword
    memcpy(rec + 8, &d4, 4);                           // 0x0040c4f9 [E-0x70] dword
    rec[0xc] = pBody[0x10];                            // 0x0040c511 MOVZX DX,byte[EAX+0x10]
    rec[0xd] = 0;                                      //  -> word [E-0x6c], high byte 0
    uint32_t len = pBody[0x10];                        // 0x0040c522 MOV ECX,[E-0x6c]; 0x0040c52c AND ECX,0xffff
    memcpy(rec + 0xe, pBody + 0x11, len);              // 0x0040c538 LEA EDI = rec+0xe, 0x0040c532 LEA ESI,[EAX+0x11]; REP MOVSD + MOVSB 0x0040c540/47 (no bound: oversized packets overrun the frame - mirrored, no guard added)
    void *mgr = g_NetMessageQueueMapPtr;               // 0x0040c549 (no NULL check)
    char *hashTbl = (char *)mgr + 0x1c;                // 0x0040c54f EBP
    void *queue = RE_FindTransformQueue_4070f0(hashTbl, netId); // 0x0040c554
    if (queue == NULL) {                               // 0x0040c55b JNZ c596
        queue = RE_Alloc20Zero10_40c810((char *)mgr + 4); // 0x0040c562
        if (queue == NULL)
            return 0;                                  // 0x0040c56d -> c665
        *(uint32_t *)queue = netId;                    // 0x0040c576
        *(uint32_t *)((char *)queue + 4) = 0;          // 0x0040c578
        *(uint32_t *)((char *)queue + 8) = 0;          // 0x0040c57b
        *(uint32_t *)((char *)queue + 0xc) = 0;        // 0x0040c57e
        RE_InsertTransformQueue_40c950(hashTbl, queue); // 0x0040c581
        // 0x0040c586..8a re-tests the fresh node and would return 0; it is
        // never NULL here, so the original falls through to c596.
    }
    if (*(uint32_t *)((char *)queue + 0x10) != 0) {    // 0x0040c596..9b
        void *node = RE_FindBySubIndex_40c770(mgr, queue, rec[1]); // 0x0040c5af
        if (node != NULL) {                            // 0x0040c5b8 JZ c60a
            if (*(uint32_t *)((char *)node + 4) < d0)  // 0x0040c5bc..c5 (JNC skips)
                RE_CopyFromWire_40c6d0(node, rec);     // 0x0040c5ce
            void *l = (void *)(uintptr_t)*(uint32_t *)((char *)node + 0x70); // c5d3
            if (l != NULL) {                           // 0x0040c5d6 JZ c5e5
                RE_FreeSubtree_406a90(mgr, l);         // 0x0040c5dd
                *(uint32_t *)((char *)node + 0x70) = 0; // 0x0040c5e2
            }
            void *r = (void *)(uintptr_t)*(uint32_t *)((char *)node + 0x74); // c5e5
            if (r != NULL) {                           // 0x0040c5e8 JZ c6bb
                RE_FreeSubtree_406a90(mgr, r);         // 0x0040c5f3
                *(uint32_t *)((char *)node + 0x74) = 0; // 0x0040c5f8
            }
            return 1;                                  // 0x0040c5fb
        }
        void *n = RE_Alloc7CRaw_40c9a0((char *)mgr + 0x10); // 0x0040c60d
        void *ins = (n != NULL) ? RE_InitBSTLinks_40c990(n) : NULL; // 0x0040c61a
        if (ins == NULL)
            return 0;                                  // 0x0040c623 -> c627
        RE_CopyFromWire_40c6d0(ins, rec);              // 0x0040c63a
        *(uint32_t *)((char *)ins + 0x78) = *(uint32_t *)((char *)queue + 4); // c63f/647
        *(uint32_t *)((char *)queue + 4) = (uint32_t)(uintptr_t)ins; // 0x0040c64a
        return 1;                                      // 0x0040c642
    }
    void *fresh = RE_Alloc7CTransform_40c8b0((char *)mgr + 0x10); // 0x0040c65a
    if (fresh == NULL)
        return 0;                                      // 0x0040c663 -> c665
    RE_CopyFromWire_40c6d0(fresh, rec);                // 0x0040c678
    void *found = RE_FindBySubIndex_40c770(mgr, queue, rec[1]); // 0x0040c68b
    if (found == NULL) {                               // 0x0040c696 JZ c6b2
        *(uint32_t *)((char *)fresh + 0x78) = *(uint32_t *)((char *)queue + 4); // c6b2/b5
        *(uint32_t *)((char *)queue + 4) = (uint32_t)(uintptr_t)fresh; // c6b8
    } else {
        RE_InsertBSTByTs_40c720(&found, fresh);        // 0x0040c69e (fastcall ECX=&slot, EDX=node)
    }
    return 1;                                          // 0x0040c6a3 / 0x0040c6bb
}

// The Update slot (+0x08) of the file-transfer vtable fptr_0053b298.
#define g_XferSendDepth_573f48 RE_GLOBAL(uint32_t, 0x00573f48) // ++ at 0x00409d5e, -- at 0x00409ea6
#define RE_SendNextChunk_40a580 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, void *, void *), 0x0040a580) // CNetFileTransferManager_SendNextChunk_34, THIS file:1212
#define RE_VfsCloseFile_4dbd80 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *, void **), 0x004dbd80) // VFS_CloseFile, explore.cpp:2274 (RET 4)

// CDynArray element with the original's signed-index idiom (0x00409d86..0x00409ebb,
// 0x00409dca..0x00409df2, 0x00409e28..0x00409e49): idx < 0 addresses the LAST
// element (nCount-1, the index value itself is not used), idx >= nCount yields
// NULL, and a NULL array yields NULL.
static inline void *NetDynArrayElem_(CDynArray *arr, int32_t idx)
{
    if (arr == NULL)
        return NULL;                                   // 0x00409d8f / 0x00409dd3
    if (idx < 0)                                       // 0x00409d8d JNZ d93 (idx>=0 -> eb2)
        return (char *)arr->pData
             + ((int32_t)arr->nCount - 1) * (int32_t)arr->nElemSize; // 0x00409d9b..a5
    if ((uint32_t)idx >= arr->nCount)                  // 0x00409eb2..bb (JL -> d9f)
        return NULL;
    return (char *)arr->pData + idx * (int32_t)arr->nElemSize; // 0x00409d9f..a5
}

// 0x00409d50 (fptr_0053b298 e2 = Update, RET 4; 00409d50..0x00409ebd whole,
// THIS session; slot 0x0053b2a0): pump the outgoing file transfers.
//  - g_XferSendDepth_573f48 ++ / -- around the walk (0x00409d50..5e / e9d..a6).
//  - arr = self+0x10 (CDynArray of SFileXferRecord); the loop bound is a local
//    copy of nCount (0x00409d67..78), re-tested at 0x00409e93 - a removal
//    decrements the bound and keeps the index, so the shifted element is
//    examined again.
//  - record state +0x4c != -2 -> next index (0x00409da7..ae).
//  - state == -2: CNetFileTransferManager_SendNextChunk_34(self, transport,
//    rec) (0x0040a580 at 0x00409dbb). Non-zero result -> next index.
//  - zero result (the read came up empty): VFS_CloseFile(g_pFileManager_5eaec0,
//    &slot) with slot = rec+0x48 when that is non-NULL (0x00409dfa..e10 - the
//    PUSH at 0x00409e0b only supplies the address of the local slot, which
//    0x00409e0c then fills); the unlink of rec+8 (0x00528780 at 0x00409e20) is
//    gated on rec+0x4c > 0, which CANNOT hold here because the record was just
//    matched against -2 - dead in the original, mirrored as a comment only.
//  - then the record is removed from the array: the following elements are
//    shifted down with crt_memmove (0x00527ee0 at 0x00409e5b), nCount-- is
//    stored (0x00409e6c), and when arr+0x14 != 0 the freed tail element is
//    zeroed with REP STOSD/STOSB (0x00409e73..8d).
uint32_t __attribute__((thiscall)) NetPacketHandler_FileTransferUpdate_00409d50(
    void *self, void *transport)
{
    g_XferSendDepth_573f48++;                          // 0x00409d59/5e
    CDynArray *arr = *(CDynArray **)((char *)self + 0x10); // 0x00409d67
    int32_t bound = (arr != NULL) ? (int32_t)arr->nCount : 0; // 0x00409d6b..78
    for (int32_t i = 0; i < bound; ) {                 // 0x00409d7c JLE / 0x00409e93 JL
        void *rec = NetDynArrayElem_(arr, i);          // 0x00409d86..a7
        if (*(int32_t *)((char *)rec + 0x4c) != -2) {  // 0x00409da7 (rec NULL faults, as the original)
            i++;                                       // 0x00409dad
            continue;
        }
        if (RE_SendNextChunk_40a580(self, transport, rec) != 0) { // 0x00409dbb
            i++;                                       // 0x00409dc4
            continue;
        }
        void *rec2 = NetDynArrayElem_(arr, i);         // 0x00409dca..f2
        if (rec2 == NULL) {                            // 0x00409df4 JZ e8f
            bound--;                                   // 0x00409e8f
            continue;
        }
        void *f = *(void **)((char *)rec2 + 0x48);     // 0x00409dfa
        if (f != NULL) {                               // 0x00409dfd JZ e15
            void *slot = f;                            // 0x00409e0c fills the pushed slot
            RE_VfsCloseFile_4dbd80(g_pFileManager_5eaec0, &slot); // 0x00409e10
        }
        // 0x00409e15..25: crt_unlink((char *)rec2 + 8) only when
        // *(int32_t *)(rec2 + 0x4c) > 0 - never true for the -2 record this
        // branch selected, so the original never unlinks here. Not executed.
        // remove element i (0x00409e28..8d); an out-of-range index skips it.
        arr = *(CDynArray **)((char *)self + 0x10);    // 0x00409e28
        if (arr != NULL) {                             // 0x00409e2f JZ e8f
            int32_t at = i;                            // 0x00409e2b EDI
            if (at < 0)
                at = (int32_t)arr->nCount - 1;         // 0x00409e38
            else if ((uint32_t)at >= arr->nCount)
                goto next;                             // 0x00409e3d JGE -> e8f
            char *data = (char *)arr->pData;
            int32_t sz = (int32_t)arr->nElemSize;      // 0x00409e41
            char *dst = data + at * sz;                // 0x00409e44..49
            int32_t move = (int32_t)arr->nCount - at - 1; // 0x00409e4b..4d
            if (move > 0)                              // 0x00409e50 JLE
                CRT_memmove(dst, data + (at + 1) * sz, (size_t)move * (size_t)sz); // 0x00409e52..5b
            arr->nCount = (uint32_t)((int32_t)arr->nCount - 1); // 0x00409e63..6c
            if (*(uint32_t *)((char *)arr + 0x14) != 0) // 0x00409e66..6f
                memset(data + (int32_t)arr->nCount * sz, 0, (size_t)sz); // EDX=newCount, 0x00409e73..8d
        }
    next:
        bound--;                                       // 0x00409e8f DEC [ESP+0x10]
    }
    g_XferSendDepth_573f48 = g_XferSendDepth_573f48 - 1; // 0x00409e9d..a6 (MOV/DEC/MOV)
    return g_XferSendDepth_573f48;                     // RET 4 returns that DEC'd value
}

// The Update slot (+0x08) of the net-id-registration vtable fptr_0053b350.
#define RE_StaticEntityRegNetId_465f00 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00465f00) // StaticEntity_RegisterNetId, entities.cpp:1219
#define RE_FloatstoneRegNetId_464960 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00464960) // Floatstone_RegisterNetId, entities.cpp:845
#define RE_JumpgateRegNetId_491d00 \
    RE_FUNC(int (__attribute__((thiscall)) *)(void *, uint32_t, uint32_t), 0x00491d00) // CJumpgateObject_RegisterNetEntityId, world.cpp:19589

// 0x0040b8d0 (fptr_0053b350 e2 = Update, RET 4; 0040b8d0..0x0040bbae whole,
// THIS session; slot 0x0053b358): re-plays the pending "register net id"
// requests once per 100 ms.
//  - not due yet (timeGetTime() < [self+0x14], JC 0x0040b8e3) -> RET with EAX
//    = that time (0x0040bb96).
//  - the request array is self+0x10 (a CDynArray), re-read at every loop head
//    (0x0040b92e). The ENTRY BASE uses the iteration counter iters through the
//    signed-index idiom (ECX = slot E-0x10, IMUL ESI,ECX at 0x0040b94a, the
//    pointer stored to slot E-0x14 at 0x0040b94f), while the FIELDS are read at
//    (base + off) with the BYTE offset EDI = 12*iters ([ECX+EDI] at 0x0040b95d,
//    0x0040ba93..9f) - the original's double advance, mirrored as is (F9a
//    audit A984m fix; the loop head used off as the index before, the asm says
//    iters). REMOVAL keys its own index on off itself (0x0040baf7, the range
//    test at 0x0040bb07, multiplicand EDI at 0x0040bb10) and its bound DEC at
//    0x0040bb6f runs on EVERY handled arm. off walks 0,12,24... (0x0040bad8);
//    iters (slot E-0x10) is the loop-bound counter (0x0040bb73..81).
//  - entry kind = *(entry) - 3 (0x0040b960..6d): 0 = static entity, 1 =
//    floatstone, 2 = jumpgate, anything else = skip the entry. Each kind walks
//    its global array (g_ObjectArrayOwner_5acb90.pArray / g_DynArrayOwner_
//    5b7508.pArray / g_pJumpgateArr_5b74e0, 0x0040b912..1e) with the same
//    signed-index idiom and calls that kind's RegisterNetId with
//    this = *(element), key = entry+4, val = entry+8 (0x0040ba9f / 0x0040ba37 /
//    0x0040b9c8); a non-zero result sets the "handled" flag.
//  - handled -> the entry is removed from the array exactly like 0x00409d50
//    (crt_memmove shift at 0x0040bb29, nCount-- 0x0040bb3a, tail zero when
//    [arr+0x14] != 0 at 0x0040bb3f), and the loop bound DEC's (0x0040bb6f);
//    unhandled -> the counter and the byte offset advance (0x0040bad3/d8).
//  - exit: timeGetTime() + 100 stored to self+0x14 (0x0040bb87..92) and that
//    value returned.
uint32_t __attribute__((thiscall)) NetPacketHandler_ReregisterNetIds_0040b8d0(
    void *self, void *a2)
{
    (void)a2;
    uint32_t now = imp_timeGetTime();                  // 0x0040b8da CALL [0x006007b0]
    if (now < *(const uint32_t *)((char *)self + 0x14)) // 0x0040b8e0 JC bb96
        return now;                                    // 0x0040bb96
    CDynArray *arr = *(CDynArray **)((char *)self + 0x10); // 0x0040b8e9
    int32_t bound = (arr != NULL) ? (int32_t)arr->nCount : 0; // 0x0040b8f2..904
    int32_t iters = 0;                                 // 0x0040b8f5 (E-0x10)
    int32_t off = 0;                                   // 0x0040b924 (E-0x18)
    if (bound <= 0)
        goto done;                                     // 0x0040b90c JLE bb87
    for (;;) {
        arr = *(CDynArray **)((char *)self + 0x10);    // 0x0040b92e (self kept in slot E-0x4, reloaded to ESI at 0x0040bb7b)
        // index = iters, NOT the byte offset: ECX comes from slot E-0x10
        // (XOR'd 0 at 0x0040b8ef/0x0040b8f5, reloaded at 0x0040bb73) and is
        // what 0x0040b94a IMULs with nElemSize; the < 0 sign test at 0x0040b93b
        // reads EDI = off (slot E-0x18) - same sign as iters, off = 12*iters.
        void *rec = NetDynArrayElem_(arr, iters);      // 0x0040b92e..4f; ESI -> slot E-0x14 at 0x0040b94f, reloaded at 0x0040b953
        uint32_t kind = *(uint32_t *)((char *)rec + off) - 3u; // 0x0040b95d..60 MOV EAX,[ECX+EDI*0x1]; SUB EAX,3
        uint32_t flag = 0;                             // 0x0040b959 (E-8)
        if (kind == 0) {                               // 0x0040b963 JZ ba4f
            CDynArray *ga = g_ObjectArrayOwner_5acb90.pArray; // 0x0040ba8b/0040bb5d
            int32_t n = (ga != NULL) ? (int32_t)ga->nCount : 0; // 0x0040ba4f..58
            for (int32_t j = 0; n > 0 && j < n; j++) { // 0x0040ba5a JLE / bab1 JL
                void *e = NetDynArrayElem_(ga, j);     // 0x0040ba66..89
                if (RE_StaticEntityRegNetId_465f00(*(void **)e,      // 0x0040ba9b/9f
                        *(uint32_t *)((char *)rec + off + 4),        // 0x0040ba97
                        *(uint32_t *)((char *)rec + off + 8)) != 0)  // 0x0040ba93
                    flag = 1;                          // 0x0040baa8
            }
        } else if (kind == 1) {                        // 0x0040b96a JZ b9e3
            CDynArray *ga = g_DynArrayOwner_5b7508.pArray;
            int32_t n = (ga != NULL) ? (int32_t)ga->nCount : 0; // 0x0040b9e3..ec
            for (int32_t j = 0; n > 0 && j < n; j++) { // 0x0040b9f0 JLE / ba49 JL
                void *e = NetDynArrayElem_(ga, j);     // 0x0040b9fe..21
                if (RE_FloatstoneRegNetId_464960(*(void **)e,        // 0x0040ba35/37
                        *(uint32_t *)((char *)rec + off + 4),        // 0x0040ba2f
                        *(uint32_t *)((char *)rec + off + 8)) != 0)  // 0x0040ba2b
                    flag = 1;                          // 0x0040ba40
            }
        } else if (kind == 2) {                        // 0x0040b96d JNZ bac7 (else)
            CDynArray *ga = (CDynArray *)g_pJumpgateArr_5b74e0;
            int32_t n = (ga != NULL) ? (int32_t)ga->nCount : 0; // 0x0040b973..7c
            for (int32_t j = 0; n > 0 && j < n; j++) { // 0x0040b980 JLE / b9dc JL
                void *e = NetDynArrayElem_(ga, j);     // 0x0040b98e..b1
                if (RE_JumpgateRegNetId_491d00(*(void **)e,          // 0x0040b9c8/ca
                        *(uint32_t *)((char *)rec + off + 4),        // 0x0040b9c0
                        *(uint32_t *)((char *)rec + off + 8)) != 0)  // 0x0040b9bc
                    flag = 1;                          // 0x0040b9d1
            }
        }
        if (flag == 0) {                               // 0x0040bacb JNZ bae8
            iters++;                                   // 0x0040bad7
            off += 12;                                 // 0x0040bad8
        } else {
            arr = *(CDynArray **)((char *)self + 0x10); // 0x0040baec..f0 (0x0040baf0 MOV ESI,[EAX+0x10] verified this session)
            if (arr != NULL) {                         // 0x0040baf3 TEST ESI / JZ bb6f
                // The removal index is the BYTE OFFSET off, not the counter:
                // 0x0040baf7 MOV EAX,[E-0x18], the range test 0x0040bb07 CMP
                // [E-0x18],nCount, and EDI (= off, or nCount-1 after the
                // clamp at 0x0040bb02) is the multiplicand at 0x0040bb10. So
                // for off >= nCount (off = 12*iters, past the first entry) the
                // original SKIPS the shift. The audit body's "at = iters" in
                // this arm does not match the asm; the asm form is kept.
                int32_t at = off;                      // 0x0040baf7
                bool remove = true;
                if (at < 0)
                    at = (int32_t)arr->nCount - 1;     // 0x0040bb02 LEA EDI,[ECX-1]: negative off clamps to the LAST element and the removal still runs (JMP 0x0040bb0d)
                else if ((uint32_t)at >= arr->nCount)
                    remove = false;                    // 0x0040bb07 CMP [E-0x18],nCount / JGE 0x0040bb6f skips the shift
                if (remove) {                          // 0x0040bb0d..
                    char *data = (char *)arr->pData;   // 0x0040bb15 MOV EBX,[ESI]
                    int32_t sz = (int32_t)arr->nElemSize; // 0x0040bb0d MOV EDX,[ESI+8]
                    char *dst = data + at * sz;        // 0x0040bb10..19
                    int32_t move = (int32_t)arr->nCount - at - 1; // 0x0040bb17 SUB ECX,EDI; DEC
                    if (move > 0)                      // 0x0040bb1e JLE
                        CRT_memmove(dst, data + (at + 1) * sz,
                                    (size_t)move * (size_t)sz); // 0x0040bb29 CALL 0x00527ee0
                    arr->nCount = (uint32_t)((int32_t)arr->nCount - 1); // 0x0040bb37/3a
                    if (*(uint32_t *)((char *)arr + 0x14) != 0) // 0x0040bb3f JZ bb5d
                        memset(data + (int32_t)arr->nCount * sz, 0, (size_t)sz); // bb41..5b REP STOSD/STOSB
                }                                        // 0x0040bb5d reloads the 3 globals, falls through
            }
            bound--;                                   // 0x0040bb6f DEC [E-0xc], reached by ALL arms: arr NULL (JZ 0x0040baf5), off out of range (JGE 0x0040bb0b), and normal removal (fall-through from 0x0040bb5d) - F9a audit A984m fix
        }
        if (iters < bound)                             // 0x0040bb7f JL b92a
            continue;
        break;
    }
done:
    now = imp_timeGetTime() + 100;                     // 0x0040bb87..8d
    *(uint32_t *)((char *)self + 0x14) = now;          // 0x0040bb92
    return now;                                        // RET 4 returns EAX
}

// The last slot: HandlePacket of the fortress-shield vtable fptr_0053b240.
#define RE_WipClear_403850 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00403850) // SWeaponImpactParams_Clear, net_sync.cpp:2566 (bare RET)
#define RE_WipClearOffset8_405950 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00405950) // SWeaponImpactParams_ClearOffset8, net_chat.cpp:964 (bare RET)
#define RE_EffectInitLocal_41aa60 \
    RE_FUNC(void (__attribute__((fastcall)) *)(void *, uint32_t, const void *, void *, \
            const float *), 0x0041aa60) // CProjectileOrEffect_InitLocalEffect, d3dapp.cpp:3499 (RET 0xc)
#define RE_FortressAbsorb_49dbf0 \
    RE_FUNC(float (__attribute__((thiscall)) *)(void *, const int32_t *, float, float, \
            void *, uint32_t *), 0x0049dbf0) // Fortress_AbsorbHitWithShieldProjectors, world.cpp:23370 (RET 0x14)
#define RE_ProjDestroy_466620 \
    RE_FUNC(void (__attribute__((thiscall)) *)(void *), 0x00466620) // Proj_Destroy, fortress.cpp:11448 (bare RET)

// 0x00408e00 (fptr_0053b240 e1 -> slot 0x0053b244; 00408e00..0x0040906b whole,
// THIS session; SUB ESP,0x234). "A projectile hit arrived for this fortress":
//  - entity = hash find (0x00403c00 + chain walk) of dword[pBody]; missing ->
//    return 0 (0x00408e5c..6c).
//  - the frame holds three objects, addressed by their entry-relative slots
//    (the array below keeps the same offsets): impact-params at E-0x21c
//    (SWeaponImpactParams_Clear 0x00403850 at 0x00408e83), a second cleared
//    block at E-0x10 (SWeaponImpactParams_ClearOffset8 0x00405950 at
//    0x00408f24) whose dwords the original pre-sets at 0x00408e8f..0x00408f24
//    (one of them to -1, E-0x134), and a CProjectileOrEffect built IN the
//    frame at E-0x22c by CProjectileOrEffect_InitLocalEffect (0x0041aa60 at
//    0x00408f35) with (this, archetype index 0 (EDX, 0x00408f2f), team =
//    pBody+0x18, owner = the fortress, pos = NULL), destroyed again at
//    0x00408f053/0x00409057 by Proj_Destroy (0x00466620) on EVERY path after
//    the lookup succeeded.
//  - every component of the fortress gets its +0x5e4 "hit this frame" flag
//    cleared (0x00408f3a..64; the out-of-range index stores through 0x00408f59
//    XOR ECX - the original faults there too, mirrored without a guard).
//  - for each of byte[pBody+0x19] net ids at pBody+0x1a+4k, hash-find the
//    entity and set its +0x5e4 = 1 (0x00408f66..8fdd; the count is a signed
//    byte compared with JBE at 0x00408f72, so <= 0 skips the loop).
//  - Fortress_AbsorbHitWithShieldProjectors(fortress, (int32_t *)pBody+4,
//    float[pBody+0xc], float[pBody+0x10], &frameEffect, &frameHitOut)
//    (0x00408fec..ff); the float return is popped unused (FSTP ST0, 0x00409007).
//  - finally hash-find dword[pBody+0x14] and set its +0x1c0 = 1
//    (0x00409002..49), destroy the frame effect and return 1.
uint32_t __attribute__((thiscall)) NetPacketHandler_FortressShieldHit_00408e00(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)transport; (void)pDpidFrom; (void)pDpidTo; (void)dwOpcode;
    alignas(16) uint8_t fr[0x234];                     // 0x00408e00 SUB ESP,0x234
    // fr[i] is the original slot E-(0x234-i); the i values below are the ones
    // the asm addresses, written out per instruction.
#define FR(i) (*(uint32_t *)(fr + (i)))
    char *session = (char *)(uintptr_t)g_NetSession_574644; // 0x00408e06
    uint32_t key = *(const uint32_t *)pBody;           // 0x00408e18
    FR(0x0) = 0;                                       // 0x00408e21 entity local
    if (key != 0) {                                    // 0x00408e1b JNZ e27
        CHashTable *tbl = (CHashTable *)(session + 0x44); // 0x00408e27
        uint32_t bucket = CHashTable_GetBucketIndex(tbl, key); // 0x00408e2d
        void *node = (void *)tbl->ppBuckets[bucket];   // 0x00408e32/35
        while (node != NULL && *(uint32_t *)node != key) // 0x00408e3c..45
            node = *(void **)((char *)node + 8);
        if (node != NULL)                              // 0x00408e47
            FR(0x0) = *(uint32_t *)((char *)node + 4); // 0x00408e4b
    }
    void *fortress = (void *)(uintptr_t)FR(0x0);       // 0x00408e58
    if (fortress == NULL)
        return 0;                                      // 0x00408e5c -> e60
    FR(0x14) = 0; FR(0x10) = 0; FR(0xc) = 0; FR(0x8) = 0; // 0x00408e73..7f
    RE_WipClear_403850(fr + 0x18);                     // 0x00408e7b/83 (E-0x21c)
    FR(0xa8) = 0;                                      // 0x00408e8f  E-0x18c
    FR(0xf0) = 0;                                      // 0x00408e96  E-0x144
    FR(0xf8) = 0;                                      // 0x00408e9d  E-0x13c
    FR(0xfc) = 0;                                      // 0x00408ea8  E-0x138
    FR(0xf4) = 0;                                      // 0x00408eb3  E-0x140
    FR(0x100) = 0xffffffffu;                           // 0x00408ebe  E-0x134
    FR(0x104) = 0; FR(0x108) = 0; FR(0x10c) = 0; FR(0x110) = 0; // 0x00408ec9..ed7 E-0x130..E-0x124
    FR(0x1e8) = 0; FR(0x1ec) = 0; FR(0x1f0) = 0;       // 0x00408ee5..ef3 E-0x4c..E-0x44
    FR(0x200) = 0; FR(0x204) = 0; FR(0x208) = 0;       // 0x00408efa..f0f E-0x34..E-0x2c
    FR(0x210) = 0; FR(0x214) = 0; FR(0x218) = 0;       // 0x00408f16..f24 E-0x24..E-0x1c
    RE_WipClearOffset8_405950(fr + 0x224);             // 0x00408e88/f24 (E-0x10)
    RE_EffectInitLocal_41aa60(fr + 0x8, 0u, pBody + 0x18, fortress, NULL); // 0x00408f2f..35
    for (int32_t i = 0; i < (int32_t)*(const uint32_t *)((char *)fortress + 0x3d8c); i++) {
        // 0x00408f46..59: the count is re-read every iteration and an
        // out-of-range index yields 0, through which the original stores.
        void *comp = (i < (int32_t)*(const uint32_t *)((char *)fortress + 0x3d8c))
            ? *(void **)(*(char **)((char *)fortress + 0x3d90) + i * 4) : NULL;
        *(uint32_t *)((char *)comp + 0x5e4) = 0;       // 0x00408f5c
    }
    uint8_t nIds = pBody[0x19];                        // 0x00408f6f/72 (JBE skips)
    if ((int32_t)nIds > 0) {                           // 0x00408f6f CMP byte,BL / JBE
        const uint32_t *ids = (const uint32_t *)(pBody + 0x1a); // 0x00408f7a
        for (uint32_t k = 0; k < nIds; k++) {          // 0x00408fd4..dd
            uint32_t id = ids[k];                      // 0x00408f7d
            if (id != 0) {                             // 0x00408f7f JZ fb5
                void *ent = NetHandler_EntityByHash_(id); // 0x00408f83..b5
                if (ent != NULL)                       // 0x00408fb7
                    *(uint32_t *)((char *)ent + 0x5e4) = 1; // 0x00408fbb
            }
        }
    }
    float damage, curZ;
    memcpy(&damage, pBody + 0xc, 4);                   // 0x00408ff1
    memcpy(&curZ, pBody + 0x10, 4);                    // 0x00408fe5
    RE_FortressAbsorb_49dbf0(fortress, (const int32_t *)(pBody + 4), damage, curZ,
                             fr + 0x8, &FR(0x4));      // 0x00408ffb..00409002
    // the float result is popped and discarded (0x00409007 FSTP ST0)
    uint32_t key2 = *(const uint32_t *)(pBody + 0x14); // 0x00409002
    if (key2 != 0) {                                   // 0x00409005 JZ 9043
        void *ent2 = NetHandler_EntityByHash_(key2);   // 0x0040900b..43
        if (ent2 != NULL)                              // 0x00409045
            *(uint32_t *)((char *)ent2 + 0x1c0) = 1;   // 0x00409049
    }
    RE_ProjDestroy_466620(fr + 0x8);                   // 0x00409053/57
    return 1;                                          // 0x0040905f
#undef FR
}

// 0x0040cce0 (fptr_0053b418 e1 = HandlePacket; 0040cce0..0040ce92 whole, THIS
// session; slot 0x0053b41c). Three entity-state opcodes; every found/miss path
// returns 1 (0x0040ce82), only an unknown opcode returns 0 (0x0040ce8d).
//  wire[0x40] (0x0040ccfd): entity = CHashTable_FindNodeByKey(session+0x44,
//    dword[pBody])->value+4 (0x00403b90 at 0x0040cd1c). Miss -> 1.
//    Gate dword[pBody+4] <= [entity+0x68] -> 1 (0x0040cd3c JBE) - the packet
//    carries a sequence stamp; newer wins.
//    Then the class block behind the entity's vtable gets: +0x168 |= / &= ~1
//    from byte[pBody+8] (0x0040cd4f..59), +0x170 = dword[pBody+9], +0xe8 =
//    dword[pBody+0xd], +0xec = dword[pBody+0x11] (0x0040cd5f..7a - the same
//    three slots Floatstone_ApplyDamage recomputes, and the original likewise
//    overwrites the float slots with raw packet dwords), and [entity+0x68] =
//    the new stamp (0x0040cd83).
//  wire[0x41] (0x0040cda6) / wire[0x42] (0x0040ce21): look the entity up (041:
//    CHashTable_GetBucketIndex + chain walk, 0x0040cdd1; 042: mask/DIV + walk
//    inlined = NetHandler_EntityByHash_), then Floatstone_ApplyDamage(entity,
//    pBody+4, (float)dword[pBody+0x10]) (0x004646c0 at 0x0040ce7d; the PUSH
//    ECX at 0x0040ce73 is only the slot the FLD/FSTP pair fills - see the
//    FSTP-[ESP] idiom).
uint32_t __attribute__((thiscall)) NetPacketHandler_EntityDamageStamp_0040cce0(
    void *self, CNetSession *transport, const uint32_t *pDpidFrom, const uint32_t *pDpidTo,
    uint32_t dwOpcode, const uint8_t *pBody)
{
    (void)self; (void)pDpidFrom; (void)pDpidTo;
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040cce8..ce
    char *session = (char *)(uintptr_t)g_NetSession_574644;
    if (dwOpcode == WireOpcode(0x40)) {                // 0x0040cd00
        uint32_t key = *(const uint32_t *)pBody;       // 0x0040cd12
        void *entity = NULL;                           // 0x0040cd2a
        if (key != 0) {                                // 0x0040cd16 JZ cd2a
            void *node = RE_CHashTable_FindNodeByKey_403b90(session + 0x44, key); // cd1c
            if (node != NULL)                          // 0x0040cd21
                entity = *(void **)((char *)node + 4); // 0x0040cd25
        }
        if (entity == NULL)
            return 1;                                  // 0x0040cd2e -> ce82
        uint32_t stamp = *(const uint32_t *)(pBody + 4); // 0x0040cd34
        if (stamp <= *(const uint32_t *)((char *)entity + 0x68)) // 0x0040cd3a JBE
            return 1;                                  // -> 0x0040ce82
        char *cls = *(char **)entity;                  // 0x0040cd47
        uint32_t flags = *(uint32_t *)(cls + 0x168);
        if (pBody[8] != 0)                             // 0x0040cd42/45
            flags |= 1u;                               // 0x0040cd51 OR 1
        else
            flags &= ~1u;                              // 0x0040cd56 AND ~1
        *(uint32_t *)(cls + 0x168) = flags;            // 0x0040cd59
        uint32_t t;
        memcpy(&t, pBody + 9, 4);  *(uint32_t *)(cls + 0x170) = t; // 0x0040cd61/64
        memcpy(&t, pBody + 0xd, 4); *(uint32_t *)(cls + 0xe8) = t; // 0x0040cd6c/6f
        memcpy(&t, pBody + 0x11, 4); *(uint32_t *)(cls + 0xec) = t; // 0x0040cd77/7a
        *(uint32_t *)((char *)entity + 0x68) = stamp;  // 0x0040cd83
        return 1;                                      // 0x0040cd86
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040cd91..9a
    if (dwOpcode == WireOpcode(0x41)) {                // 0x0040cda9
        uint32_t key = *(const uint32_t *)pBody;       // 0x0040cdb6
        void *entity = NULL;                           // 0x0040cde5
        if (key != 0) {                                // 0x0040cdba JZ cde5
            CHashTable *tbl = (CHashTable *)(session + 0x44); // 0x0040cdbc
            uint32_t bucket = CHashTable_GetBucketIndex(tbl, key); // 0x0040cdc2
            void *node = (void *)tbl->ppBuckets[bucket]; // 0x0040cdc7/ca
            while (node != NULL && *(uint32_t *)node != key) // 0x0040cdd1..dd
                node = *(void **)((char *)node + 8);
            if (node != NULL)                          // 0x0040cddc
                entity = *(void **)((char *)node + 4); // 0x0040cde0
        }
        if (entity != NULL) {                          // 0x0040cde9 JZ ce82
            float dmg;
            memcpy(&dmg, pBody + 0x10, 4);             // 0x0040cdef FLD [+0x10]
            RE_FloatstoneApplyDamage_4646c0(entity, (void *)(pBody + 4), dmg); // ce78/7d
        }
        return 1;                                      // 0x0040ce01 / 0x0040ce82
    }
    if (!g_bNetOpcodeTableInit_573d38) NetOpcodeTable_Initialize(); // 0x0040ce0c..15
    if (dwOpcode == WireOpcode(0x42)) {                // 0x0040ce24
        uint32_t key = *(const uint32_t *)pBody;       // 0x0040ce2c
        if (key != 0) {                                // 0x0040ce30 JZ ce6a
            void *entity = NetHandler_EntityByHash_(key); // 0x0040ce32..6a
            if (entity != NULL) {                      // 0x0040ce6c JZ ce82
                float dmg;
                memcpy(&dmg, pBody + 0x10, 4);         // 0x0040ce70 FLD [+0x10]
                RE_FloatstoneApplyDamage_4646c0(entity, (void *)(pBody + 4), dmg); // ce7d
            }
        }
        return 1;                                      // 0x0040ce82
    }
    return 0;                                          // 0x0040ce8d
}

} // extern "C"
#endif // STRAT_STANDALONE
