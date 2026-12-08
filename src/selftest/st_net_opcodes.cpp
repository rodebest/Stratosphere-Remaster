// Differential self-tests for src/game/net_opcodes.cpp (I65/M116 chunk 1).
// Only 0x00407430 and 0x00407450 are testable: the other five of the chunk need the
// CRT heap (0x00407520/0x004077e0 -> 0x005230f0) or an active DirectPlay transport
// (0x004081d0/0x00408430/0x00408740 tail-call 0x00414650); those were checked against
// the Ghidra disassembly of their whole bodies instead (logs/maya_progress.md 335).
#include "../core/selftest.h"
#include <windows.h>
#include <stdint.h>
#include "../game/mpsetup.h"          // CNetSession, SNetPlayerTableEntry
#include "../game/containers.h"       // CHashTable, SHashNode
#include "../data/globals.h"

// CNetKeepAliveTimer: mpsetup.h (one definition, work log 11.57)

// Both functions stamp/compare timeGetTime() (CALL [0x006007b0] at 0x00407433,
// 0x0040749b/4b0) - with the real clock the two sides run at different milliseconds
// and the stamp buffer / boundary comparison race (seen failing case 102: stamps off
// by 1). The body pins the IAT slot to a fixed-return stub BEFORE the call and
// restores it right after. SLOT 0x006007b0 IS IN .idata (0x00600000..0x006016ba,
// objdump -h this session), which the harness neither resets (.data/.bss only) nor
// rewrites - leaving the stub in place poisons every LATER test that waits on the
// clock (a full run with pin-no-restore died at ~test 158). The stub is a 0-arg
// RET-0 function, exactly what the CALL [slot] sites expect.
// M126a: the REBUILT side no longer reads that slot - src/game/net_opcodes.cpp calls
// timeGetTime directly, through THIS DLL's winmm import. The import pointer is the
// libwinmm symbol `__imp__timeGetTime@0` (nm libwinmm.a this session; the asm label
// must keep the @0 decoration - scratch/probe.py showed the plain-spelled label does
// NOT link with this toolchain). Writing it pins our own .idata slot (writable: the
// loader fills it at load; build 2026-11-14 showed the merged .idata region is NOT
// writable in the built DLL (the pin access-violated at both tests), so the page is
// made writable around the write and its original protection restored). Both pins
// are taken and released together, so neither leaks into a later test.
extern "C" void *st_imp_timeGetTime asm("__imp__timeGetTime@0");
static uint32_t re_st_fixedTimeGetTime(void) { return 0x11223344u; }
static uint32_t st_savedTimeGetTimeIat;
static void *st_savedOurIat;
static DWORD st_ourIatOldProt;

static void st_pinFixedTime(void)
{
    st_savedTimeGetTimeIat = *(uint32_t *)(uintptr_t)0x006007b0;
    *(uint32_t *)(uintptr_t)0x006007b0 = (uint32_t)(uintptr_t)&re_st_fixedTimeGetTime;
    VirtualProtect(&st_imp_timeGetTime, sizeof st_imp_timeGetTime, PAGE_READWRITE,
                   &st_ourIatOldProt);
    st_savedOurIat = st_imp_timeGetTime;
    st_imp_timeGetTime = (void *)&re_st_fixedTimeGetTime;
}

static void st_restoreTimeGetTime(void)
{
    DWORD tmp;
    *(uint32_t *)(uintptr_t)0x006007b0 = st_savedTimeGetTimeIat;
    st_imp_timeGetTime = st_savedOurIat;
    VirtualProtect(&st_imp_timeGetTime, sizeof st_imp_timeGetTime, st_ourIatOldProt, &tmp);
}

// 0x00407430: thiscall(self, slot [ESP+8]), RET 4. Random timer contents, slot 0..3
// (lastHeard[] covers +0x24..+0x30); both sides call timeGetTime() once (pinned).
RE_SELFTEST(0x00407430, "CNetKeepAliveTimer_IsPeerAlive", 300)
{
    st_pinFixedTime();
    CNetKeepAliveTimer *self = (CNetKeepAliveTimer *)st.buf(0, sizeof(CNetKeepAliveTimer));
    st.fill(self, sizeof(CNetKeepAliveTimer));
    int slot = (int)st.range(0, 3);
    int r = st.call<int (__attribute__((thiscall)) *)(CNetKeepAliveTimer *, int)>(self, slot);
    st_restoreTimeGetTime();
    st.ret(r);
}

// 0x00407450: thiscall(timer, transport [ESP+0x14], pFromDpid [ESP+0x18], x, x), RET 0x10.
// The transport is a st.buf with a live CS at +0x34 and a 4-entry pPlayers table;
// the dpid is planted so ~half the cases match (slot 0 hits the +0x20 store quirk).
// The timeGetTime stamp into self is pinned (see st_pinFixedTime).
RE_SELFTEST(0x00407450, "CNetKeepAliveTimer_OnReceiveKeepAlivePing", 300)
{
    st_pinFixedTime();
    CNetKeepAliveTimer *self = (CNetKeepAliveTimer *)st.buf(0, sizeof(CNetKeepAliveTimer));
    st.fill(self, sizeof(CNetKeepAliveTimer));

    CNetSession *t = (CNetSession *)st.buf(1, sizeof(CNetSession));
    st.fill(t, sizeof(CNetSession));

    SNetPlayerTableEntry *players =
        (SNetPlayerTableEntry *)st.buf(2, 4 * sizeof(SNetPlayerTableEntry));
    st.fill(players, 4 * sizeof(SNetPlayerTableEntry));

    uint32_t *fromDpid = (uint32_t *)st.buf(3, sizeof(uint32_t));
    st.fill(fromDpid, sizeof(uint32_t));

    InitializeCriticalSection(&t->csLock);
    t->pPlayers = players;
    int count = (int)st.range(0, 4);
    t->nMaxPlayers = count;

    if (count > 0 && st.range(0, 1)) {
        int matchSlot = (int)st.range(0, (uint32_t)(count - 1));
        players[matchSlot].dpid = *fromDpid;
    }

    int ret = st.call<int (__attribute__((thiscall)) *)(
        CNetKeepAliveTimer *, CNetSession *, const uint32_t *, int, int)>(
        self, t, fromDpid, 0, 0);
    st_restoreTimeGetTime();
    DeleteCriticalSection(&t->csLock);
    st.ret(ret);
}

// ---------------------------------------------------------------------------
// I65 chunk 2 (P116d/e/f, 2026-11-04). NOT testable: 0x00408960 (chat manager +
// transport CS), 0x004089c0/0x00409070/0x00409270/0x004093a0 (tail-call 0x00414650),
// 0x00409100 (calls CFortress_RaiseAlertTimerByIndex 0x0043cbb0 on live state),
// 0x00409650 (heap frees via 0x00523220) - each was read IN FULL against the Ghidra
// disassembly of its body instead (net_opcodes.cpp comments cite the asm).
// ---------------------------------------------------------------------------

// 0x004092f0: thiscall(unused, x4, pkt [ESP+0x14]), RET 0x14. Looks entityId up in
// the hash embedded in the .data global [0x00574644] + 0x44 (nBuckets/ppBuckets/mask
// = +0x44/+0x48/+0x4c, asm 0x004092fc..19 - the P116e prep's "g_EntityMgr" form is
// WRONG, fixed toward the asm), stamps the CFortress impulse triple at
// +0x16c/+0x190/+0x194 (init value = float at .data [0x005ae4f0], truncated via
// CALL 0x005283d0 - set to small exact values on both sides). Float fields are set
// to finite values so the x87 (original) and SSE (rebuilt) adds agree.
RE_SELFTEST(0x004092f0, "NetRecv_VelocityImpulse_12", 300)
{
    uint8_t *facade = (uint8_t *)st.buf(0, 0x50);
    SHashNode **buckets = (SHashNode **)st.buf(1, 4 * sizeof(SHashNode *));
    SHashNode *node = (SHashNode *)st.buf(2, sizeof(SHashNode));
    uint8_t *ent = (uint8_t *)st.buf(3, 0x200);
    uint8_t *pkt = (uint8_t *)st.buf(4, 0x0c);
    st.fill(ent, 0x200);

    *(uint32_t *)(facade + 0x44) = 4;                   // nBuckets
    *(SHashNode ** *)(facade + 0x48) = buckets;         // ppBuckets
    *(uint32_t *)(facade + 0x4c) = 3;                   // mask: bucket = id & 3
    g_NetSession_574644 = (CNetWorldSyncManager *)facade;             // .data global read at 0x004092fc
    g_NetImpulseTimerInit_5ae4f0 = (float)st.range(1, 100); // timer-init stamp, exact small int

    uint32_t id = st.range(1, 100);
    buckets[0] = buckets[1] = buckets[2] = buckets[3] = NULL;
    node->key = id;
    node->value = ent;
    node->pNext = NULL;
    buckets[id & 3] = node;

    if (st.range(0, 3) == 0)                            // ~25%: entity absent (id 0 or other)
        *(uint32_t *)(pkt + 0) = (st.range(0, 1) == 0) ? 0u : id + 1;
    else
        *(uint32_t *)(pkt + 0) = id;

    if (st.range(0, 1) == 0)                            // exercise the timer==0 clear branch
        *(int32_t *)(ent + 0x16c) = 0;
    *(float *)(ent + 0x190) = (float)st.range(0, 1000) * 0.125f; // finite accumulators (st.fill bits could be NaN)
    *(float *)(ent + 0x194) = (float)st.range(0, 1000) * 0.0625f;
    *(float *)(pkt + 4) = (float)st.range(0, 2000) - 1000.0f;    // dx, dy finite
    *(float *)(pkt + 8) = (float)st.range(0, 2000) - 1000.0f;

    int ret = st.call<int (__attribute__((thiscall)) *)(
        void *, void *, const uint32_t *, int, int, const uint8_t *)>(
        (void *)0, (void *)0, (const uint32_t *)0, 0, 0, pkt);
    st.ret(ret);
}

// 0x00409100: NetRecv_EnergyTransfer_11 - thiscall(unused ECX, x4, pkt [ESP+0x14]
// = arg5, RET 0x14). Body read IN FULL this session (decomp/strat_all.asm slice
// 0x00409100..0x00409262): id1 = pkt[0]; if 0 -> RET 0 (0x00409112 JZ); hash-lookup
// id1 via CALL 0x00403c00 (CHashTable_GetBucketIndex, ECX = facade+0x44 at
// 0x00409114..1a) in buckets [0x00574644]+0x48, walk node+0 key / node+8 next
// (0x00409129..32), value = node+4 = fortress ESI; miss -> RET 0 (0x00409143
// XOR EAX). Count comps at [ESI+0x3d8c], array [ESI+0x3d90] (0x0040914d..52);
// loop 0x00409166..87 counts comps whose WORD [[comp+0x54c]+0x48] == 6 (EBP=6 at
// 0x00409157). If that count EBX != 0: FILD EBX + FDIVR pkt[4] + FSTP dword
// (0x00409191..a3), then loop 0x004091b1..e9 per comp: type-6 comp+0x558 float =
// comp+0x558 - (pkt[4]/EBX) * [0x00577928] (FMUL 0x004091ce, FSUBR/FSTP
// 0x004091d4/da). Unconditionally at 0x004091eb: FLD [0x0057792c], CALL __ftol
// 0x005283d0, store EAX at [ESI+0x178] (0x004091f8); PUSH 0 + CALL
// 0x0043cbb0 CFortress_RaiseAlertTimerByIndex(ECX = fort, idx 0): Ghidra-checked
// trivial - max([fort+0x170], table [0x005464a0][0]). Then key2 = pkt[8] (0x00409205..
// 09, inlined bucket: mask [0x4c] != 0 -> AND (0x0040921d), else DIV [0x44]
// (0x00409227)); lookup same table; hit -> MOV EAX,[EAX+4]; if EAX != 0 write
// [EAX+0x1c0] = 1 (0x0040924e); MOV EAX,1, RET 0x14.
// Fakeable with st.buf slots only (the earlier I65 note "needs live state" predates
// the 0x004092f0 facade precedent at the top of this file). The .data constants
// [0x00577928]/[0x0057792c] are pinned to 0.5f/4.0f on both sides so the x87 (orig)
// and SSE (rebuilt) math is bit-exact: share = pkt[4]/EBX with pkt[4] = EBX * 2^k
// exact, FMUL by 2^-1 exact, ftol of an exact integer (half-even == truncation),
// accumulator 64.0 - exact small values stays in the exact 32-bit range.
RE_SELFTEST(0x00409100, "NetRecv_EnergyTransfer_11", 300)
{
    // one facade slot: facade | 4 buckets | 2 hash nodes | pkt | 2 comp arrays
    uint8_t *f = (uint8_t *)st.buf(0, 0xC0);
    SHashNode **buckets = (SHashNode **)(f + 0x50);      // facade+0x48 -> these
    SHashNode *nodes = (SHashNode *)(f + 0x60);          // nodes[0] id1->fort, [1] id2->obj2
    uint8_t *pkt = f + 0x80;
    SHashNode **compsA = (SHashNode **)(f + 0x90);       // 4 slots
    SHashNode **compsB = (SHashNode **)(f + 0xA0);       // 3 slots

    uint8_t *fort = (uint8_t *)st.buf(1, 0x3EA0);        // last touched +0x3d90
    uint8_t *comps = (uint8_t *)st.buf(2, 8 * 0x560);    // comp+0x54c/+0x558
    uint8_t *defs = (uint8_t *)st.buf(3, 8 * 0x50);      // def+0x48 WORD
    uint8_t *obj2 = (uint8_t *)st.buf(4, 0x1D0);         // +0x1c0 write
    st.fill(fort, 0x3EA0);
    st.fill(comps, 8 * 0x560);
    st.fill(defs, 8 * 0x50);
    st.fill(obj2, 0x1D0);
    st.fill(f, 0xC0);

    *(uint32_t *)(f + 0x44) = 4;                        // nBuckets
    *(SHashNode ** *)(f + 0x48) = buckets;
    *(uint32_t *)(f + 0x4c) = 3;                        // mask != 0: never DIV, always AND
    g_NetSession_574644 = (CNetWorldSyncManager *)f;
    g_NetEnergyScale_577928 = 0.5f;                // energy scale, exact power of 2
    g_NetEnergyTimerInit_57792c = 4.0f;                // ftol source -> 4 in EAX both sides

    int nA = (int)st.range(0, 4);
    (void)st.range(0, 3);   // was nB, never used; the draw stays so later inputs do not shift
    *(uint32_t *)(fort + 0x3d8c) = (uint32_t)nA;        // the looped-over count (fort A)
    *(SHashNode ** *)(fort + 0x3d90) = compsA;
    for (int i = 0; i < 4; ++i) {
        compsA[i] = (SHashNode *)(comps + i * 0x560);
        *(SHashNode **)(comps + i * 0x560 + 0x54c) = (SHashNode *)(defs + (i & 3) * 0x50);
        *(uint16_t *)(defs + (i & 3) * 0x50 + 0x48) =
            (uint16_t)(st.range(0, 1) ? 6 : st.range(0, 9));
        *(float *)(comps + i * 0x560 + 0x558) = 64.0f;  // exact accumulator
    }
    for (int i = 0; i < 3; ++i) {                       // fort B: only via id1 miss/absent
        compsB[i] = (SHashNode *)(comps + (4 + i) * 0x560);
        *(SHashNode **)(comps + (4 + i) * 0x560 + 0x54c) = (SHashNode *)(defs + 4 * 0x50);
        *(uint16_t *)(defs + 4 * 0x50 + 0x48) = 6;
        *(float *)(comps + (4 + i) * 0x560 + 0x558) = 64.0f;
    }

    uint32_t id1 = st.range(1, 100), id2 = st.range(1, 100);
    buckets[0] = buckets[1] = buckets[2] = buckets[3] = NULL;
    nodes[0].key = id1; nodes[0].value = fort; nodes[0].pNext = NULL;
    nodes[1].key = id2; nodes[1].value = obj2; nodes[1].pNext = NULL;
    if (st.range(0, 3) != 0) buckets[id1 & 3] = &nodes[0];  // ~75% hit: run the body
    if (st.range(0, 3) != 0) buckets[id2 & 3] = &nodes[1];  // ~75%: second key resolves

    int e6 = 0;
    for (int i = 0; i < nA; ++i)
        if (*(uint16_t *)(defs + (i & 3) * 0x50 + 0x48) == 6) e6++;
    int k = (int)st.range(1, 3);
    *(uint32_t *)(pkt + 0) = (st.range(0, 5) == 0) ? 0u : id1;  // ~17%: RET 0 early
    *(float *)(pkt + 4) = (float)(e6 * (1 << k));      // share = 2^k exact when e6 > 0
    *(uint32_t *)(pkt + 8) = (st.range(0, 3) == 0) ? 0u : id2;

    int ret = st.call<int (__attribute__((thiscall)) *)(
        void *, void *, void *, void *, void *, const uint8_t *)>(
        (void *)0, (void *)0, (void *)0, (void *)0, (void *)0, pkt);
    st.ret(ret);
}

// ---------------------------------------------------------------------------
// I65 chunk 3 (P116g/h/i/j, 2026-11-04). NOT testable:
// - 0x00409c40 / 0x00409c10: fastcall ECX/EDX + stack args with CALLEE pop
//   (RET 4 / RET 8 at 0x00409c56..0x00409d16 / 0x00409c33). Rebuilt as
//   naked stubs; an st.call prototype would let the harness pop again after
//   the callee already did (P116h's "self-test yes" is wrong - same reason
//   0x00408430 is untested). Both were read IN FULL against the asm.
// - 0x00409d20 (tail-calls 0x00414650), 0x00409820 (VFS/heap/network),
//   0x00409ed0 / 0x0040a170 / 0x0040a3a0 (VFS + CRITICAL_SECTION + network):
//   each read IN FULL against this session's asm (net_opcodes.cpp comments
//   cite the addresses).
// ---------------------------------------------------------------------------

// 0x00409bf0: thiscall(CNetSeqCounter *ECX, int slot [ESP+4], uint32_t
// *pOut [ESP+8]), RET 8. self = &transport->pNetIdCounters (the field at
// CNetSession+0x4c, mpsetup.h:116): *pOut = counters[slot]; counters[slot]++.
RE_SELFTEST(0x00409bf0, "CNetSequenceCounter_NextSeq", 300)
{
    uint32_t *counters = (uint32_t *)st.buf(0, 16 * sizeof(uint32_t));
    st.fill(counters, 16 * sizeof(uint32_t));
    uint32_t *out = (uint32_t *)st.buf(1, sizeof(uint32_t));
    st.fill(out, sizeof(uint32_t));

    int slot = (int)st.range(0, 15);

    st.call<void (__attribute__((thiscall)) *)(uint32_t **, int, uint32_t *)>(
        &counters, slot, out);
    st.ret(*out);
    st.ret(counters[slot]);
}

// 0x0040a660: thiscall(self, uint16_t *pSum [ESP+4], const uint8_t *pData
// [ESP+8], int n [ESP+0xc]), RET 0xc. *sum += buf[i] (16-bit wrap) for i < n;
// n <= 0 leaves *sum alone. self (ECX) is never read, so NULL is fine.
RE_SELFTEST(0x0040a660, "NetFile_AccumulateByteChecksum", 300)
{
    uint16_t *sum = (uint16_t *)st.buf(0, sizeof(uint16_t));
    st.fill(sum, sizeof(uint16_t));
    uint8_t *data = (uint8_t *)st.buf(1, 256);
    st.fill(data, 256);
    int32_t n = (int32_t)st.range(0, 260) - 4;
    st.call<void (__attribute__((thiscall)) *)(void *, uint16_t *, const uint8_t *, int)>(
        (void *)0, sum, data, n);   // NULL would be deduced as int (chunk-1 recipe)
    st.ret(*sum);
}

// ---------------------------------------------------------------- I122 (M117 leftovers)

// 0x0040a690 CNetFileXfer_FindTransferIndexById: thiscall(ECX = mgr), stack id,
// RET 4. mgr+0x10 = the CDynArray (buf 1) over the record block (buf 2, six
// 0x78 records, random-filled ids); count 0..6 and half the cases keep
// transfers NULL (the 0040a694..9d / 0040a69f..a7 selects). Half the cases plant
// the queried id into one record so the hit path (and the i it returns) is
// exercised; everything observable is the return index/-1 (st.ret).
RE_SELFTEST(0x0040a690, "CNetFileXfer_FindTransferIndexById", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint32_t *, uint32_t);
    uint32_t *mgr = (uint32_t *)st.buf(0, 0x14);
    st.fill(mgr, 0x14);
    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    uint8_t *recs = (uint8_t *)st.buf(2, 6 * 0x78);
    st.fill(recs, 6 * 0x78);
    int32_t count = (int32_t)st.range(0, 6);
    mgr[0x10 / 4] = (st.rand() & 1) ? (uint32_t)(uintptr_t)arr : 0u;
    arr->pData = recs;
    arr->nCount = count;
    arr->nElemSize = 0x78;
    uint32_t id = st.rand();
    if ((st.rand() & 1) && count > 0) {
        uint32_t hit = st.range(0, (uint32_t)count - 1);
        *(uint32_t *)(recs + hit * 0x78 + 0x04) = id;      // force one match
    }
    st.ret(st.call<Fn>(mgr, id));
}

// 0x0040a6d0 CNetFileXfer_CloseAndRemoveTransfer: thiscall(ECX = mgr), stack
// (idx, flag), RET 8. Constrained to the I/O-free paths: every record's +0x48
// (pFile) and +0x4c (state) are zeroed, so VFS_CloseFile (0x004dbd80 via the
// NULL [0x005eaec0] here) and CRT_remove (0x00528780, file system) never run.
// Everything else is pure buffer work: record pick (idx -2..5, incl. the idx<0
// last-element and idx>=count return-1 paths), the 0x00527ee0 memmove shift,
// nCount-- and the bZeroInit(+0x14) zero-last gate. count >= 1 keeps the idx<0
// pick inside the block. Buffers 1/2 (array header + records) are compared.
RE_SELFTEST(0x0040a6d0, "CNetFileXfer_CloseAndRemoveTransfer", 300)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint32_t *, int32_t, int32_t);
    uint32_t *mgr = (uint32_t *)st.buf(0, 0x14);
    st.fill(mgr, 0x14);
    CDynArray *arr = (CDynArray *)st.buf(1, sizeof(CDynArray));
    uint8_t *recs = (uint8_t *)st.buf(2, 6 * 0x78);
    st.fill(recs, 6 * 0x78);
    for (int i = 0; i < 6; i++) {
        *(uint32_t *)(recs + i * 0x78 + 0x48) = 0;         // pFile -> no VFS close
        *(uint32_t *)(recs + i * 0x78 + 0x4c) = 0;         // state -> no CRT_remove
    }
    mgr[0x10 / 4] = (st.rand() & 1) ? (uint32_t)(uintptr_t)arr : 0u;
    arr->pData = recs;
    arr->nCount = (int32_t)st.range(1, 5);
    arr->nElemSize = 0x78;
    arr->bZeroInit = (int32_t)(st.rand() & 1);
    int32_t idx = (int32_t)st.range(0, 7) - 2;             // -2..5
    int32_t flag = (int32_t)(st.rand() & 1);
    st.ret(st.call<Fn>(mgr, idx, flag));
}

// 0x0040ad70 CNetPlayerStateSync_OnReceivePlayerString_39: thiscall + 5 stack
// args (only arg2 = &senderId and arg5 = payload used), RET 0x14, returns 1.
// self block (buf 0, 0x44 + 4 string slots of 0x100) random-filled; payload
// (buf 1, 0x120) random with a FORCED NUL in [5..0x100] so the SCASB scan
// (strlen+1 <= 0xfc bytes copied to self+0x44+idx*0x100, from payload+5 with
// the terminator) always stays inside both buffers. idx = payload[4] (0..3),
// seq = payload[0..3].
// Both the id-gate stores (+0x14/+0x24/+0x34) and the string copy show in the
// compared self/payload buffers.
RE_SELFTEST(0x0040ad70, "CNetPlayerStateSync_OnReceivePlayerString_39", 250)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint8_t *, uint32_t, const uint32_t *,
                                                    uint32_t, uint32_t, const uint8_t *);
    uint8_t *self = (uint8_t *)st.buf(0, 0x44 + 4 * 0x100);
    st.fill(self, 0x44 + 4 * 0x100);
    uint8_t *pay = (uint8_t *)st.buf(1, 0x120);
    st.fill(pay, 0x120);
    pay[4] = (uint8_t)st.range(0, 3);
    pay[st.range(5, 0x100)] = 0;                       // terminator inside the window
    uint32_t *idp = (uint32_t *)st.buf(2, 4);
    idp[0] = st.rand();
    st.ret(st.call<Fn>(self, st.rand(), idp, st.rand(), st.rand(), pay));
}

// 0x0040aaa0 NetSend_BroadcastOpcode_43 / 0x0040aae0 NetSend_PeerOpcode_44:
// the old I122 "NO self-test (live sender 0x00414650)" is SUPERSEDED 2026-11-24:
// both are RE_SELFTEST'd in the M136z c3 block at the end of this file (the
// netst_sendArm arms make the sender safe). Bodies read IN FULL against
// decomp/strat_all.asm (net_opcodes.cpp I122 block); note the aae0 table stride
// 0x10 (SHL 4 at 0040aaf3) where the M117 reply and Ghidra both said *4.

// ---------------------------------------------------------------- M136z (2026-11-24)
// Audit of 8 blind RE_REPLACE hooks in net_opcodes.cpp (asm slices in the session-562
// pack). Cross-file callees go through the RE_FUNC VA macros at net_opcodes.cpp:44
// (0x00414650) / :319 (0x00403f70) and world.cpp's 0x0047f3e0 - with NO hooks
// installed (selftest.h header) BOTH sides execute the same 1998 body, so its
// established early arms are divergence-free fixtures (stp_sendArm, st_net_sync.cpp:2467):
//   pPeerMask[0] == 0 -> 0x00414650 returns 1 (0x0041465a..63 -> 0x004148a5);
//   mask != 0 + transport[+0x220] != 0 (guaranteed-send arm, skips the reliable-seq
//   counter chain at 0x00414696) + transport[+0x30c..0x320] = 0 (packet-pool free
//   head [S+0x31c] NULL) -> CNetPacketHeap_AllocBlock NULL -> return 0
//   (0x00414742 CMP / 0x00414746..4f; st_net_sync.cpp:1063-1067, st_mpsetup.cpp:121).
// 0x00403f70 chat: g_MissionScriptVM_5bdeac = NULL -> return 1 (0x00404011/0x004040e5
// JZ); the slot<0 arm additionally needs g_NetSession_574644 = NULL (0x00403fa9).
// Cheat_DecodeAndExecuteString 0x0047f3e0 (same body both sides) stricmps the 30
// X0R-0xBA cheat words (world.cpp:10885) - a DIGITS-only msg can never match.

// Wire-table + transport arms shared by the four tail-call senders. `t` is the
// 0x400-byte transport "this"; lazy=1 arms the lazy NetOpcodeTable_Initialize path
// exactly like stp_sendArm (heap table unobserved, gate+pointer ignored).
static void netst_sendArm(re_st_ctx &st, uint8_t *t, int lazy)
{
    st.fill(t, 0x400);
    memset(t + 0x30c, 0, 0x14);              // packet pool -> alloc NULL (arm "0")
    t[0x220] = 1;                            // bUseGuaranteedSend != 0 -> skip seq chain
    if (lazy) {
        g_bNetOpcodeTableInit_573d38 = 0;    // sender CALLs 0x00407520 (mallocs table)
        st.ignore(0x00573d38, 0x10);
    } else {
        g_bNetOpcodeTableInit_573d38 = 1;
        uint8_t *wire = (uint8_t *)st.buf(7, 0x40);
        st.fill(wire, 0x40);
        g_abyWireOpcodeTable_573d3c = wire;  // indexed at +0x09/+0x0e/+0x13/+0x1e
    }
    st.ignore(0x0056f930, 0x500);            // SmartHeap stats (Q52/340 recipe)
}

// 0x004081d0 NetSend_CoalescedPairs_1E: fastcall ECX=transport, EDX=data, RET 0
// (pack asm 0x004081d0..19). len=(data[8]&0x7f)*2+9 at 0x004081d8..de goes only into
// the callee's dead-arg slots on these arms; wire byte [tbl+0x1e] (0x004081ff); mask
// = g_5745b8 by value into stack slot E-0x4 (0x004081f6/0x00408202). Both mask arms
// observed via st.ret (1 / 0); the data buffer is unchanged (send reads only).
RE_SELFTEST(0x004081d0, "NetSend_CoalescedPairs_1E", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint8_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint8_t *data = (uint8_t *)st.buf(1, 0x40);
    st.fill(data, 0x40);
    g_5745b8 = st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, data));
}

// 0x00408430 NetSend_LocalSlotInfo_0E: fastcall ECX=transport, EDX=&peerMask + ONE
// stack arg (info), RET 0x4 (0x004084fb..fe). MinGW fastcall IS MSVC-style
// callee-cleanup with ECX/EDX register args - shown by this session's objdump of
// build/dinput.dll: _Z21NetSend_ChatPacket_09...@16 ends in `ret $0x8`, and
// NetSend_ActiveSubObjects_10 starts `mov %edx,%esi`. RET n == 4 * (stack args), so
// the st.call<F> prototype and the naked seam (net_opcodes.cpp:285) agree on ESP;
// the I65 chunk-3 "the harness pops again" worry (line 253-259) applies only where
// RET n does NOT match the stack-arg count, not here.
// Fixture: gate [+0x30] < 0 && [+0x2c] != 0 (0x0040843b..47) both arms; CS
// static-init idiom at +0x34 (IAT Enter/Leave [0x0060058c]/[0x00600618], real
// kernel32, same on both sides); dpid scan stride 0x20 (0x0040845c..70) match arm;
// found slot stored at +0x30 (0x0040847e) and the g_PeerSlotClearMask_5423b8[slot]
// AND chain into g_5745b4/b8/bc (0x00408483..ae) all compared; the 9-byte payload
// (slot byte + two UNALIGNED info dwords at +1/+5, 0x004084b4..cf) is stack-local
// (not compared); 0x00414650 runs with reliable=0 (PUSH 0x0 at 0x004084e2): mask 0
// -> 1, mask != 0 + zero packet pool -> 0.
RE_SELFTEST(0x00408430, "NetSend_LocalSlotInfo_0E", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, void *, const uint32_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint8_t *players = (uint8_t *)st.buf(1, 4 * 0x20);
    st.fill(players, 4 * 0x20);
    uint32_t *info = (uint32_t *)st.buf(2, 0x10);   // info[0] and info+8 read (0x004084bf..cf)
    st.fill(info, 0x10);
    uint32_t *mask = (uint32_t *)st.buf(3, 4);      // PUSH EBP (0x004084ef)
    *mask = st.range(0, 1) ? 0u : (st.rand() | 1u);

    *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)players;
    *(int32_t *)(t + 0x14) = (int32_t)st.range(0, 4);
    if (st.range(0, 1)) {                          // gate-true arm (scan + store)
        *(int32_t *)(t + 0x30) = -1;
        *(uint32_t *)(t + 0x2c) = st.rand() | 1u;  // dpidLocalPlayer != 0
        int32_t n = *(int32_t *)(t + 0x14);
        if (n > 0 && st.range(0, 1))               // ~half: dpid match in the table
            *(uint32_t *)(players + st.range(0, (uint32_t)n - 1u) * 0x20) =
                *(uint32_t *)(t + 0x2c);
    } else {                                       // gate-false arm
        *(uint32_t *)(t + 0x30) = st.range(0, 7);  // nLocalPlayerSlot >= 0
        *(uint32_t *)(t + 0x2c) = st.rand() | 1u;
    }
    memset(t + 0x34, 0, 0x18);
    ((CRITICAL_SECTION *)(t + 0x34))->LockCount = -1;   // static-init CS idiom
    for (int i = 0; i < 8; i++)
        g_PeerSlotClearMask_5423b8[i] = st.rand() | 0xF0u;
    g_5745b4 = st.rand(); g_5745b8 = st.rand(); g_5745bc = st.rand();
    st.ret(st.call<Fn>(t, mask, info));
}

// 0x00408740 NetSend_PeerOpcode_13: fastcall ECX=transport, EDX=data, RET 0
// (0x00408740..8b). ownerIdx = data[0] >> (transport[+0x50] & 0x1f) (0x0040874d..52),
// mask = the first dword of the 16-byte slot g_pPeerMaskSlots_5422c0 + ownerIdx*0x10
// (0x00408765..6d); wire [tbl+0x13]; fixed len 0x1d; mask pushed at stack E-0x4.
// Fixture keeps ownerIdx in 0..18 (slot 0x5423e0 stays below kNetPeerPriMask_5423f8).
RE_SELFTEST(0x00408740, "NetSend_PeerOpcode_13", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint32_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    // M145-33 (review t3_s0747): shift now reaches 28, where `idx << shift`
    // genuinely wraps for idx >= 2^(32-shift), and the pinned slot is the one the
    // function READS (data[0] >> shift, 0x0040874d-52 SHR + 0x00408765 SHL 4),
    // not idx. (The reviewer's arithmetic was off - 18<<24 does not overflow -
    // so the old fixture never actually produced data[0] >> shift != idx; the
    // wrap class simply was not generated.) Wrapped owner <= 0xFFFFFFFF>>28 = 15,
    // unwrapped <= 18, so the window stays under kNetPeerPriMask_5423f8.
    uint32_t shift = st.range(0, 28);
    *(uint32_t *)(t + 0x50) = shift;
    uint32_t idx = st.range(0, 18);
    uint32_t lo = shift ? (st.rand() & ((1u << shift) - 1u)) : 0u;
    uint32_t *data = (uint32_t *)st.buf(1, 0x20);
    st.fill(data, 0x20);
    data[0] = (idx << shift) | lo;
    uint32_t owner = data[0] >> shift;                // (idx<<shift) mod 2^32, then >>shift
    *(uint32_t *)(uintptr_t)(0x005422c0 + owner * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, data));
}

// 0x00408960 NetRecv_ChatPacket_09: thiscall ECX unused (forwarded; the 1998 body
// leaves it out of the chat call - net_sync.cpp:2972), stack (transport E+0x4,
// pFromDpid E+0x8, x, x, msg E+0x14), RET 0x14 (0x004089b4). CS at transport+0x34
// via IAT [0x0060058c]/[0x00600618] (real kernel32 both sides; static-init idiom
// LockCount=-1, st_net_sync.cpp:1106-1112), dpid scan over pPlayers stride 0x20
// (0x0040897a..8d), slot=-1 on miss (0x00408996 OR ESI,-1), then 0x00403f70 with
// ECX = g_pModal573bbc: msg byte 0 -> targetMode (digits 0x30..0x39, public branch),
// VM NULL -> return 1 (0x004040e5 JZ). Both arms observable: st.ret and the CS block
// in the compared transport buffer (deterministic kernel32 Enter/Leave state).
RE_SELFTEST(0x00408960, "NetRecv_ChatPacket_09", 250)
{
    typedef int (__attribute__((thiscall)) *Fn)(
        void *, void *, const uint32_t *, int, int, const char *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x58);
    st.fill(t, 0x58);
    uint8_t *players = (uint8_t *)st.buf(1, 4 * 0x20);
    st.fill(players, 4 * 0x20);
    uint32_t *fromDpid = (uint32_t *)st.buf(2, 4);
    st.fill(fromDpid, 4);
    char *msg = (char *)st.buf(3, 0x120);
    for (int i = 0; i < 0x11f; i++)
        msg[i] = (char)('0' + (st.rand() % 10));   // digits: never a cheat word
    msg[0x11f] = 0;

    *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)players;   // pPlayers (0x00408980)
    *(int32_t *)(t + 0x14) = (int32_t)st.range(0, 4);         // nMaxPlayers (0x00408971)
    memset(t + 0x34, 0, 0x18);
    ((CRITICAL_SECTION *)(t + 0x34))->LockCount = -1;        // static-init CS idiom

    int32_t n = *(int32_t *)(t + 0x14);
    if (n > 0 && st.range(0, 1))                             // ~half: dpid match
        *(uint32_t *)(players + st.range(0, (uint32_t)n - 1u) * 0x20) = *fromDpid;

    *(uint32_t *)(uintptr_t)0x00573bbc = (uint32_t)(uintptr_t)st.buf(4, 0x10);
    g_MissionScriptVM_5bdeac = NULL;   // 0x00403f70 -> 0x00404011/0x004040e5 -> 1
    g_NetSession_574644 = (CNetWorldSyncManager *)NULL;      // slot<0 arm 0x00403fa9
    st.ret(st.call<Fn>((void *)0, t, fromDpid, 0, 0, msg));
}

// 0x004089c0 NetSend_ChatPacket_09: fastcall ECX=transport, EDX=&peerMask + TWO
// stack args (mode E+0x4, text E+0x8), RET 0x8 (0x00408a3a..40) - expressible as a
// MinGW fastcall prototype (the @16 objdump evidence at the 0x00408430 test above;
// RET 0x8 == 2 stack args). The stack payload (SUB ESP,0xa4: mode byte 0x004089e7,
// strncpy 0x00528220 n=0xa0 at +1 0x004089da..eb, inlined strlen LEA/SCASB/NOT/DEC
// 0x004089f0..0x00408a0d, len+2 0x00408a0f) is not compared, but the text[0x9f]=0
// store (0x00408a01) writes through the CALLER's buffer - visible - and the pinned
// NUL < 0x9f makes strncpy pad the rest so the strlen is well-defined (no UNINIT
// stack scan past the payload). Wire byte [tbl+9] (0x00408a28); mask passed by
// pointer from EDX (PUSH EBX 0x00408a2e); 0x00414650 arms reliable=1: mask 0 -> 1,
// mask != 0 + +0x220 arm + zero packet pool -> 0.
RE_SELFTEST(0x004089c0, "NetSend_ChatPacket_09", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, uint32_t *, uint32_t, char *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint32_t *mask = (uint32_t *)st.buf(1, 4);
    *mask = st.range(0, 1) ? 0u : (st.rand() | 1u);
    char *text = (char *)st.buf(2, 0xa8);           // +0x9f store inside
    for (int i = 0; i < 0xa0; i++)
        text[i] = (char)('0' + (int)(st.rand() % 10u));
    // M145-33 (review t3_s0747): text[0x9f] is ALWAYS non-zero before the
    // 0x00408a01 store (digits) - that part of the row was already covered. The
    // NUL may now also sit AT 0x9f (1/4 of cases): strncpy includes it (0x9f <
    // 0xa0, no padding past it), strlen lands on the maximum well-defined value.
    // The >= 0xa0 unterminated path stays unarmable: strncpy(dest,src,0xa0) then
    // leaves the SUB ESP,0xa4 payload unterminated and the inlined SCASB strlen
    // (0x004089f0-0x00408a0d) walks into the frame's saved registers / return
    // address - bytes that differ between the 1998 side and the rebuilt side, so
    // no fixture can make the send length equal. (fixlog: partial arm + cap.)
    if (st.range(0, 3) == 0) text[0x9f] = 0;
    else text[st.range(0, 0x9e)] = 0;               // NUL strictly before +0x9f
    st.ret(st.call<Fn>(t, mask, st.rand(), text));
}

// 0x00409070 NetSend_ActiveSubObjects_10: fastcall ECX=transport, EDX=data, RET 0
// (0x00409070..c8). len = data[+0x19]*4 + 0x1a (0x0040907b/0x00409083 LEA EBP,
// [EAX*4+0x1a] - the byte is UNSIGNED), ownerIdx/mask exactly the 0x00408740 pattern
// (0x0040907e/0x0040908f SHR ESI,CL, 0x004090a2 SHL ESI,4, 0x004090aa slot read),
// wire [tbl+0x10] (0x004090a5); reliable=1 (0x004090a8), extra=0.
RE_SELFTEST(0x00409070, "NetSend_ActiveSubObjects_10", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint32_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint32_t shift = st.range(0, 24);
    *(uint32_t *)(t + 0x50) = shift;
    uint32_t idx = st.range(0, 18);
    uint32_t lo = shift ? (st.rand() & ((1u << shift) - 1u)) : 0u;
    uint8_t *data = (uint8_t *)st.buf(1, 0x40);
    st.fill(data, 0x40);
    *(uint32_t *)data = (idx << shift) | lo;
    data[0x19] = (uint8_t)st.rand();                 // unsigned *4 + 0x1a length byte
    *(uint32_t *)(uintptr_t)(0x005422c0 + idx * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, (const uint32_t *)data));
}

// 0x00407520 NetOpcodeTable_Initialize: __cdecl, no args, RET 0 (pack asm
// 0x00407520..1e). Fixture owns the .data reserved-opcode array at 0x005413f0 and its
// count at 0x00541424 (array span 0x34 -> max 13 entries). Entries are {byte c,0,0,0}
// from a 4-symbol alphabet: duplicates are abundant for the dedup path AND byte-identical,
// so the 1998 qsort (0x00528530 + comparator 0x00407620) and our CRT_qsort may break
// ties differently without EVER changing a compared .data byte; the sorted-unique scan
// and the map fill (0x004075b5..0x00407615; dl BYTE, the wrap-to-0 and out<size exits
// both reachable) then run on identical bytes. count=0 reaches the full 256-entry
// fill (dl wraps: 0x00407607 JZ); count=13 all-distinct... (4 symbols -> dups likely).
// Observables: the .data table + count, the gate 0x00573d38 (final entry count), the
// heap table pointer ignored (malloc 0x100 differs per side) + SmartHeap stats.
RE_SELFTEST(0x00407520, "NetOpcodeTable_Initialize", 200)
{
    uint8_t *tbl = (uint8_t *)(uintptr_t)0x005413f0;
    for (int i = 0; i < 13; i++) {                   // (0x541424-0x5413f0)/4 == 13
        tbl[i * 4]     = (uint8_t)(0x10 * (1 + (int)st.range(0, 3)));
        tbl[i * 4 + 1] = 0; tbl[i * 4 + 2] = 0; tbl[i * 4 + 3] = 0;
    }
    *(uint32_t *)(uintptr_t)0x00541424 = st.range(0, 13);
    st.ignore(0x00573d3c, 4);          // heap table pointer (0x0040753c)
    st.ignore(0x0056f930, 0x500);      // SmartHeap stats (malloc leaked on both sides)
    st.call<void (*)()>();
    st.ret(*(uint32_t *)(uintptr_t)0x00573d38);      // gate = entry count (0x00407615)
    st.ret(*(uint32_t *)(uintptr_t)0x00541424);      // count after dedup
}

// 0x004077e0 CNetPacketDispatcher_Ctor: thiscall ECX=self, RET 0 (pack asm
// 0x004077e0..4c). Two heap mallocs (0x18 header + 0x180 data; failure paths
// unreachable in the harness). EAX = self (0x00407847); self[0] is the heap header
// pointer -> st.ret its non-NULLness, then zero it so the compared buffer matches
// (the M136r CArchiveFile_Construct sanitization pattern). +4..+0x14 must be 0
// (0x00407838..44) - the buffer compare proves it.
RE_SELFTEST(0x004077e0, "CNetPacketDispatcher_Ctor", 100)
{
    uint8_t *self = (uint8_t *)st.buf(0, 0x18);
    st.fill(self, 0x18);
    st.ignore(0x0056f930, 0x500);      // SmartHeap stats (0x18 + 0x180 leaked)
    uint32_t r = (uint32_t)(uintptr_t)
        st.call<uint8_t * (__attribute__((thiscall)) *)(uint8_t *)>(self);
    st.ret(r == (uint32_t)(uintptr_t)self);          // EAX = self
    st.ret(*(uint32_t *)(self + 0x00) != 0);         // pArray = malloc(0x18)
    *(uint32_t *)(self + 0x00) = 0;                  // heap value not comparable
}

// ---------------------------------------------------------------- M136z chunk 2 (session 563)

// 0x00409270 NetSend_EnergyTransfer_11: fastcall ECX=transport, EDX=data, RET 0
// (pack asm 0x00409270..bb). ownerIdx = data[0] >> (transport[+0x50] & 0x1f)
// (0x0040927d MOV ESI,[EDI] / 0x00409282 SHR ESI,CL), mask = first dword of the
// 16-byte slot g_pPeerMaskSlots_5422c0 + ownerIdx*0x10 (0x00409295 SHL ESI,4 /
// 0x0040929d), stored in the entry PUSH ECX slot E-0x4 (0x004092a5) whose ADDRESS
// goes to 0x00414650 (0x004092aa LEA EAX,[ESP+0x1c] / 0x004092af PUSH EAX); wire
// byte [tbl+0x11] via DL (0x00409298), fixed len 0xc (0x004092a3), reliable 1
// (0x0040929b), pSeqOut 0 (0x00409293). Same fixture as the 0x00408740 test
// (chunk 1): ownerIdx kept 0..18, both 0x00414650 arms observable via st.ret.
RE_SELFTEST(0x00409270, "NetSend_EnergyTransfer_11", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint32_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint32_t shift = st.range(0, 24);
    *(uint32_t *)(t + 0x50) = shift;
    uint32_t idx = st.range(0, 18);
    uint32_t lo = shift ? (st.rand() & ((1u << shift) - 1u)) : 0u;
    uint32_t *data = (uint32_t *)st.buf(1, 0x40);
    st.fill(data, 0x40);
    data[0] = (idx << shift) | lo;                    // data[0] >> shift == idx
    *(uint32_t *)(uintptr_t)(0x005422c0 + idx * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, data));
}

// 0x004093a0 NetSend_VelocityImpulse_12: fastcall ECX=transport, EDX=data, RET 0
// (pack asm 0x004093a0..eb) - byte-for-byte the 0x00409270 pattern with wire byte
// [tbl+0x12] (0x004093c8 MOV DL,[ECX+0x12]). Fixture = the 0x00408740 one.
RE_SELFTEST(0x004093a0, "NetSend_VelocityImpulse_12", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint32_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    uint32_t shift = st.range(0, 24);
    *(uint32_t *)(t + 0x50) = shift;
    uint32_t idx = st.range(0, 18);
    uint32_t lo = shift ? (st.rand() & ((1u << shift) - 1u)) : 0u;
    uint32_t *data = (uint32_t *)st.buf(1, 0x40);
    st.fill(data, 0x40);
    data[0] = (idx << shift) | lo;
    *(uint32_t *)(uintptr_t)(0x005422c0 + idx * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, data));
}

// 0x00409650 CNetFileTransferManager_ScalarDeletingDtor: thiscall ECX=self + flags
// E+0x4 (byte read 0x00409679, TEST AL,1 0x00409683), RET 4 (0x00409694).
// MOV [ESI],0x53b298 (0x00409657) BEFORE freeing transfers(+0x10): pData (0x00409661
// TEST / CALL 0x00523220 0x00409668) then the header itself (0x00409671), MOV
// [ESI],0x53b120 (0x0040967d), flag&1 -> Mem_Free(self) (0x00409688), EAX=self
// (0x00409690). Chunk-2 heap-dtor recipe (st_vfs.cpp:1202): heap self when bit 0
// is armed; st.buf self with bit 0 forced clear (Mem_Free of an st.buf address
// faults the harness pool); transfers and pData always heap or 0.
RE_SELFTEST(0x00409650, "CNetFileTransferManager_ScalarDeletingDtor", 32)
{
    typedef uint8_t *(__attribute__((thiscall)) *Fn)(uint8_t *, uint32_t);
    st.ignore(0x0056f920, 0x400);            // SmartHeap stats (alloc/free pairs)
    bool heapSelf = (st.range(0, 2) == 0);
    uint8_t *self;
    if (heapSelf) {
        self = (uint8_t *)crt_malloc(0x18);
        st.ret(self != 0);
    } else {
        self = (uint8_t *)st.buf(0, 0x18);
        st.fill(self, 0x18);
    }
    *(uint32_t *)(self + 0x00) = 0xA5A5A5A5u;        // overwritten at 0x00409657/7d
    int arm = (int)st.range(0, 2);                   // 0 no arr / 1 arr+data / 2 arr only
    *(uint32_t *)(self + 0x10) = 0;
    st.ret((uint32_t)arm);
    if (arm != 0) {
        CDynArray *arr = (CDynArray *)crt_malloc(sizeof(CDynArray));
        st.ret(arr != 0);
        memset(arr, 0, sizeof(CDynArray));
        if (arm == 1) {
            void *pd = crt_malloc(0x10);
            st.ret(pd != 0);
            arr->pData = pd;
        }
        *(uint32_t *)(self + 0x10) = (uint32_t)(uintptr_t)arr;
    }
    uint32_t flags = (heapSelf ? 1u : 0u) | (2u * (st.rand() & 1u));
    st.ret(flags);
    uint8_t *r = st.call<Fn>(self, flags);
    st.ret(r == self);                               // MOV EAX,ESI 0x00409690
}

// 0x00409d20 CNetTransport_SendReliablePacketWrapper: thiscall ECX=transport +
// FIVE stack args (pPeerMask, opcode, pData, len, extra), RET 0x14 (0x00409d40).
// Pure arg shuffle (pack asm 0x00409d20..40): reads E+0x10/E+0x14 first, pushes
// (arg5, 1, arg4, arg3, arg2, arg1) -> callee sees (&peerMask, op, pData, len,
// reliable PINNED 1 at 0x00409d2d, pSeqOut=extra); ECX passthrough (never
// clobbered); tail CALL 0x00414650, EAX passthrough, RET 0x14. The extra arg is a
// dead slot on both sender arms (mask-0 head return / pool-NULL alloc return).
RE_SELFTEST(0x00409d20, "CNetTransport_SendReliablePacketWrapper", 200)
{
    typedef int (__attribute__((thiscall)) *Fn)(
        void *, uint32_t *, uint8_t, const uint8_t *, int, int);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, 0);                         // +0x220 arm + zero packet pool
    uint32_t *mask = (uint32_t *)st.buf(1, 4);
    *mask = st.range(0, 1) ? 0u : (st.rand() | 1u);  // -> 1 / -> 0
    uint8_t *payload = (uint8_t *)st.buf(2, 0x40);
    st.fill(payload, 0x40);
    int len = (int)st.range(1, 0x40);
    st.ret(st.call<Fn>(t, mask, (uint8_t)st.range(1, 0x70), payload, len,
                       (int)st.rand()));
}

// 0x00409c40 CDynArray_InsertAt: fastcall ECX=arr, EDX=elem, stack index E+0x4,
// RET 4 (0x00409c56/0x00409d16 c2 0400 - a MinGW fastcall prototype is the right
// seam, see the @16 objdump note at the 0x00408430 test above; the I65 chunk-3
// "the harness pops again" worry is wrong: RET 4 == 1 stack arg).
// arr==0 -> 0 (0x00409c4d JL-free XOR EAX); index<0 || index>count -> index=count
// (0x00409c59..6b: JL / CMP ESI,ECX / JLE keeps index==count); count==capacity
// (0x00409c70) -> grow: newCap = capacity + nGrowBy(+0x10), CALL 0x005231c0
// realloc(pData, newCap*elemSize) (0x00409c8a), NULL -> 0 (0x00409c94 JNZ path);
// store ptr+capacity (0x00409ca8/aa), bZeroInit(+0x14)!=0 -> zero the appended
// tail (0x00409cb4..c8 STOSD/STOSB); shift [idx,count) up one (0x00409cdf..e8 CALL
// 0x00527ee0 when count-idx > 0); copy element from EDX (MOVSD/MOVSB, tail size&3,
// 0x00409cf0..03); count++ (0x00409d05..0b); EAX 1 (0x00409d0f).
// Heap pointers differ per side: capture the element block content with
// st.ret_bytes, then null pData in the compared header (Ctor pattern).
RE_SELFTEST(0x00409c40, "CDynArray_InsertAt", 200)
{
    typedef uint32_t (__attribute__((fastcall)) *Fn)(CDynArray *, const void *, int32_t);
    st.ignore(0x0056f920, 0x400);            // SmartHeap stats (realloc both sides)
    if (st.range(0, 7) == 0) {              // arr == NULL arm
        st.ret(st.call<Fn>((CDynArray *)0, (const void *)0, 0));
        return;
    }
    CDynArray *arr = (CDynArray *)st.buf(0, sizeof(CDynArray));
    arr->nCapacity = (int32_t)st.range(0, 4);
    arr->nCount = (int32_t)st.range(0, (uint32_t)arr->nCapacity);   // count <= capacity
    arr->nElemSize = (int32_t)st.range(1, 7);
    arr->nGrowBy = (int32_t)st.range(0, 3);
    arr->bZeroInit = (int32_t)(st.rand() & 1);
    if (arr->nCapacity > 0) {
        size_t old = (size_t)arr->nCapacity * (size_t)arr->nElemSize;
        arr->pData = crt_malloc(old);       // heap block: realloc-able by 0x005231c0
        st.ret(arr->pData != 0);
        st.fill(arr->pData, old);           // identical old bytes on both sides
    }
    uint8_t elem[8];
    st.fill(elem, sizeof elem);
    int32_t idx = (int32_t)st.range(0, 6) - 1;               // -1..5
    uint32_t r = st.call<Fn>(arr, elem, idx);
    st.ret(r);
    st.ret(arr->nCount);
    st.ret(arr->nCapacity);
    uint32_t total = (uint32_t)arr->nCapacity * (uint32_t)arr->nElemSize;
    if (total > 64) total = 64;                              // <= (4+3)*7 = 49
    if (arr->pData && total)
        st.ret_bytes(arr->pData, total);                     // element block content
    arr->pData = 0;                                          // heap value not comparable
}

// ---- M136z c2 mock-VFS fixture: the PROVEN st_options.cpp:76-198 pattern.
// With NO hooks installed both sides call the intact 1998 VFS trio (net_opcodes.cpp
// declares VFS_Open/VFS_CloseFile/NotifyRead as RE_FUNC at 0x004dbcf0 / 0x004dbd80 /
// 0x004de290, net_opcodes.cpp:609-612). Call shapes (st_options.cpp:81-104, asm
// there THIS file's precedent): VFS_Open = thiscall ECX=mgr + (path,mode,src,line),
// RET 0x10 -> CALL [mgr->vtable+0x14]; result stored in the line slot, and on
// non-NULL the embedded openFiles list (mgr+0x04) is entered via ITS vtable slot
// +0x0c, one pushed &slot, RET 4 (no-op stub; VFS_Open re-reads the slot).
// VFS_Close 0x004dbd80 (thiscall, 1 arg, RET 4) with openFiles.unk_04=0 and an
// empty list walks to the stream's vtable slot +0x00 dtor (PUSH 1, RET 4) and
// zeroes the caller's slot - all in st_options' proven walk. NotifyRead 0x004de290
// (fastcall ECX=stream EDX=n) walks the four .bss listener dwords 0x005e94d8..,
// zero in the never-initialised self-test process (st_options.cpp:94-96).
// Carve of the 0x100-byte fixture slot (asm.py 0x004dbcf0 THIS session: open via
// CALL [[mgr]]+0x14 RET 0x10; on non-NULL ONLY (0x004dbd14 JZ) the embedded
// openFiles list at mgr+0x04 is entered: EAX = [mgr+0x04] = LIST VTABLE (first
// dword of the embedded list), ECX = mgr+0x04, PUSH &result-slot, CALL [EAX+0xc]
// callee-pops 4; result re-read from the slot at 0x004dbd24; RET 0x10. The open
// stub's result-or-NULL flag sits at c+0x2c, past the real 0x2c-byte manager
// (st_options' fx+0x2c/0x30 idiom). The three vtables must NOT overlap - an
// openFiles-vtable slot inside the mgr vtable re-entered the open stub (ret
// $0x10 over-pop) and jumped into the path string at 0x005414a9 (found by
// the BAD report of session 563):
//   +0x00 mgr | +0x04 openFiles list (embedded: vtable, unk_04 +0x08, count
//   +0x0c, iterHead +0x10, head +0x14, tail +0x18) | +0x2c openStub slot
//   | +0x38 stream | +0x60 mgr vtable | +0x78 openFiles vtable | +0x88 stream
//   vtable (+0x00 dtor, +0x0c Tell, +0x10 Seek, +0x20 Read, +0x2c Write) | +0xC0 name bytes
//   (the Write slot c+0xB4 FORCED moving the name bytes from +0xB0 - see below)
struct Netst_Stream {              // +0x00..+0x17 real CVirtualFile (vfs.h), tail fixture
    void    *vtable;               // +0x00
    char    *filename;             // +0x04
    void    *f08, *f10, *f14;      // +0x08 mode / +0x0c subMode / +0x10 sourceFile
    int32_t  sourceLine;           // +0x14
    uint8_t *image;                // +0x18 fixture: bytes the Read stub serves
    int32_t  imageLen;             // +0x1c fixture: file size
    int32_t  pos;                  // +0x20 fixture: Tell/Seek position
};

static void * __attribute__((thiscall)) netst_vOpen(void *mgr, const char *path,
        const char *mode, const char *srcFile, int32_t line)
{
    (void)path; (void)mode; (void)srcFile; (void)line;
    return *(void **)((uint8_t *)mgr + 0x2c);        // stream or NULL (armed by body)
}
static void __attribute__((thiscall)) netst_vAdd(void *self, void **pp)
{
    (void)self; (void)pp;                           // VFS_Open re-reads the slot
}
static int __attribute__((thiscall)) netst_vTell(Netst_Stream *s) { return s->pos; }
static void __attribute__((thiscall)) netst_vSeek(Netst_Stream *s, int off, int org)
{
    s->pos = (org == 2) ? s->imageLen + off
                        : (org == 1 ? s->pos + off : off);
}
// stream vtable +0x20 (vfs.h:83: thiscall self + (buf, size, items), RET 0xc).
// The original 0x00409c10 pushes (items=EDI, size=EDX, buf=ECX) - last PUSH is the
// leftmost arg - so the stub reads (dst, size, items) exactly like the proven
// c3c0MockRead at st_fortress.cpp:3409 (0042c3de PUSH 1 / size / buf). SendFile
// arms items=1, so bytes = size*items = size.
static int __attribute__((thiscall)) netst_vRead(Netst_Stream *s, void *dst, int size,
                                                 int items)
{
    int n = size * items;
    int left = s->imageLen - s->pos;
    if (n > left) n = left;
    if (n > 0) memcpy(dst, s->image + s->pos, (size_t)n);
    s->pos += n;
    return n;
}
// stream vtable +0x2c (vfs.h Write: thiscall self + (buf, size, items), RET 0xc).
// The 0x0040a170 chunk-Write pushes (1, len, data) at 0x0040a22e..32 -> the same
// last-PUSH-leftmost rule as netst_vRead: stub(self, data, len, 1).
static int __attribute__((thiscall)) netst_vWrite(Netst_Stream *s, const void *src,
                                                  int size, int items)
{
    int n = size * items;
    int left = s->imageLen - s->pos;
    if (n > left) n = left;
    if (n > 0) { memcpy(s->image + s->pos, src, (size_t)n); s->pos += n; }
    else n = 0;
    return n;
}
static void __attribute__((thiscall)) netst_vDtor(void *self, int flag)
{
    (void)self; (void)flag;                          // the stream is an st.buf
}

static void netst_vfsArm(re_st_ctx &st, uint8_t *c, uint8_t *image, int imageLen,
                         int open)
{
    (void)st;
    g_pFileManager_5eaec0 = (void *)c;
    *(void  **)(c + 0x00) = c + 0x60;                // mgr vtable
    *(void  **)(c + 0x04) = c + 0x78;                // embedded openFiles list vtable
    *(void  **)(c + 0x2c) = open ? c + 0x38 : (void *)0;
    Netst_Stream *s = (Netst_Stream *)(c + 0x38);
    s->vtable = c + 0x88;
    s->filename = (char *)(c + 0xC0);
    s->f08 = s->f10 = s->f14 = s->filename;
    s->sourceLine = 0;
    s->image = image; s->imageLen = imageLen; s->pos = 0;
    void **vt = (void **)(c + 0x60);
    vt[0x14 / 4] = (void *)&netst_vOpen;
    ((void **)(c + 0x78))[0x0c / 4] = (void *)&netst_vAdd;
    void **sv = (void **)(c + 0x88);
    sv[0x00 / 4] = (void *)&netst_vDtor;
    sv[0x0c / 4] = (void *)&netst_vTell;
    sv[0x10 / 4] = (void *)&netst_vSeek;
    sv[0x20 / 4] = (void *)&netst_vRead;
    sv[0x2c / 4] = (void *)&netst_vWrite;
    // filename bytes at +0xC0, NOT +0xB0: the stream vtable at +0x88 spans its
    // slots up to +0x2c = c+0xB4 - the old +0xB0 name bytes were the literal
    // 0x00000074 there, so the 0x0040a170 Write CALL [vtable+0x2c] jumped to
    // address 0x74 (the session-564 WEAK fault at 00000074).
    *(uint32_t *)(c + 0xC0) = 0x78742E73u;           // "s.x" NUL-terminated (st.buf zeroed)
    *(uint32_t *)(c + 0xC4) = 0x00000074u;
}

// deterministic lowercase name "netxfr_<2 digits>.bin" - never a real file, so
// CRT_remove (0x00528780 / crt_unlink) deterministically FAILs on both sides.
static void netst_putname(re_st_ctx &st, char *p)
{
    static const char base[] = "netxfr_00.bin";
    memcpy(p, base, sizeof base);
    p[7] = (char)('0' + (int)st.range(0, 9));
    p[8] = (char)('0' + (int)st.range(0, 9));
}

// 0x00409c10 VFile_ReadWithProgressCallback: fastcall ECX=pBuf, EDX=size + stack
// (count E+0x4, stream E+0x8), RET 8 (0x00409c33 c2 0800). It calls the stream
// vtable slot +0x20 (0x00409c21 ff 50 20) with ECX = stream and the pushed
// (count, size, pBuf) - no stack adjust -> RET 0xc - then CALL 0x004de290
// NotifyRead with EDX = bytes read (0x00409c2a), EAX = bytes (0x00409c2f). The
// I65 chunk-3 "untestable fastcall" claim (line 253-259) was WRONG: RET 8 ==
// 2 stack args, a MinGW fastcall prototype is the exact seam (the 0x00408430
// objdump note at line 441-448).
RE_SELFTEST(0x00409c10, "VFile_ReadWithProgressCallback", 200)
{
    typedef uint32_t (__attribute__((fastcall)) *Fn)(
        void *, uint32_t, uint32_t, Netst_Stream *);
    uint8_t *carve = (uint8_t *)st.buf(0, 0x100);
    uint8_t *img = (uint8_t *)st.buf(1, 0x100);
    st.fill(img, 0x100);
    netst_vfsArm(st, carve, img, (int)st.range(0, 0x100), 1);
    Netst_Stream *f = (Netst_Stream *)(carve + 0x38);
    uint8_t *dst = (uint8_t *)st.buf(2, 0x100);
    st.fill(dst, 0x100);
    uint32_t r = st.call<Fn>(dst, st.range(1, 0x40), st.range(0, 3), f);
    st.ret(r);                                       // dst/carve compared as buffers
}

// 0x00409820 CNetFileTransferManager_SendFile: thiscall ECX=self + 6 stack args
// (transport, pPeerMask, callback, cbCtx, path, displayName), RET 0x18
// (0x00409864/0x00409b15/0x00409bd2). Flow per the pack asm (this session):
// rec REP STOSD 0x1e dwords; VFS_Open(mgr=g_pFileManager_5eaec0, path, rb, file,
// 0x4e) 0x00409853 -> NULL -> RET 0 (0x0040985e); id: ResolveLocalPlayerSlot
// (ECX=transport+0x04, cache at table+0x2c=t+0x30 >=0) 0x00409889 then
// NextSeq(ECX=&transport+0x4c, counters [t+0x4c] -> 16 dwords, t+0x60) 0x00409892;
// CRT_strncpy(rec.name+0x08, disp?disp:path, 0x3f) 0x004098b4; state=-1
// (0x004098bd); size probe Tell/Seek(0,2)/Tell/Seek(cur,0) 0x004098cc..ec ->
// +0x50; chunk = SAR(t+0x144,1)-6 -> +0x58 (0x004098fc..07); numChunks WORD
// (size+chunk) DIV chunk -> +0x5c (0x0040990b/16; DIV by zero AVOIDED: t+0x144
// pinned >= 0x20); checksum loop 0x0040994b..88: n=min(remaining,0x1f3), read via
// 0x00409c10 (r==0 -> JBE exit), NetFile_AccumulateByteChecksum 0x0040a660,
// remaining -= n, JG; Seek(saved,0); WORD sum -> +0x60 (0x004099a5/ac);
// peers = 16-way NEG/SBB popcount of kNetPeerPriMask_5423f8.. & *pPeerMask
// (0x0040999f..b4) -> +0x64/+0x68; allOk +0x6c=1; cbCtx +0x74 / callback +0x70
// (0x00409ad3/e1); CDynArray_InsertAt(self->transfers, &rec, -1) 0x00409ae8 ->
// 0 -> VFS_CloseFile + RET 0 (0x00409b04); header pkt {id, name strlen+1 copy,
// size +0x44, chunk +0x48, cks +0x4a} on the stack; WireOpcode(0x32) gate
// 0x00573d38 (lazy CALL 0x00407520 armed 1/8); CALL 0x00409d20 wrapper with the
// CALLER's pPeerMask pointer (PUSH EBX 0x00409b9b), len 0x4c, extra 0 ->
// 0x00414650 arms (mask-0 -> 1; mask!=0 + netst_sendArm zeroed pool -> 0) -> on
// 0: FindTransferIndexById + CloseAndRemoveTransfer (state=-1 -> CRT_remove +
// VFS_Close on the mock stream) -> RET 0; on 1 -> RET 1 (empty dtor 0x00404200).
RE_SELFTEST(0x00409820, "CNetFileTransferManager_SendFile", 120)
{
    typedef int (__attribute__((thiscall)) *Fn)(
        uint32_t *, uint8_t *, uint32_t *, void *, void *, const char *, const char *);
    st.ignore(0x0056f920, 0x400);        // CRT/SmartHeap bookkeeping (remove/realloc)
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    *(uint32_t *)(t + 0x30)  = st.range(0, 15);        // table(+4)+0x2c: cached local slot
    *(uint32_t *)(t + 0x4c)  = (uint32_t)(uintptr_t)(t + 0x60);  // pNetIdCounters struct
    for (int i = 0; i < 16; i++) *(uint32_t *)(t + 0x60 + i * 4) = st.rand();
    *(uint32_t *)(t + 0x144) = st.range(0x20, 0x400);  // chunk = (>>1)-6 >= 10 (no DIV 0)
    *(uint32_t *)(t + 0x3f0) = st.range(0, 1) ? 0u : (st.rand() | 1u);   // sender arm
    uint8_t *carve = (uint8_t *)st.buf(1, 0x100);
    uint8_t *img = (uint8_t *)st.buf(2, 0x220);
    st.fill(img, 0x220);
    netst_vfsArm(st, carve, img, (int)st.range(0, 0x200), (int)(st.range(0, 3) != 0));
    uint32_t *self = (uint32_t *)st.buf(3, 0x18);      // +0x10 transfers
    CDynArray *arr = (st.range(0, 3) == 0) ? NULL : (CDynArray *)st.buf(4, sizeof(CDynArray));
    if (arr) {
        arr->nCount = (int32_t)st.range(0, 1);
        arr->nElemSize = 0x78;
        arr->nCapacity = 2;
        arr->nGrowBy = 1;
        arr->bZeroInit = 1;                            // grown tail = zeros (deterministic)
        arr->pData = crt_malloc(2 * 0x78);
        st.ret(arr->pData != 0);
        st.fill(arr->pData, 2 * 0x78);
        st.ret_bytes(arr->pData, 2 * 0x78);            // old element block (both sides)
    }
    self[0x10 / 4] = (uint32_t)(uintptr_t)arr;
    char *names = (char *)st.buf(5, 0x90);
    netst_putname(st, names);                          // path
    netst_putname(st, names + 0x48);                   // displayName (separate name)
    const char *disp = st.range(0, 2) ? (names + 0x48) : (const char *)0;
    int r = st.call<Fn>(self, t, (uint32_t *)(t + 0x3f0),
                        (void *)0, (void *)0x5A5A0000u, names, disp);
    st.ret(r);
    if (arr) {
        st.ret((uint32_t)arr->nCount);
        st.ret((uint32_t)arr->nCapacity);
        st.ret_bytes(arr->pData, (size_t)arr->nCapacity * 0x78u);
        arr->pData = 0;                                // heap value not comparable
    }
}

// 0x00409ed0 CNetFileTransferManager_OnReceiveFileHeader_32: thiscall ECX=self +
// (transport, pFromDpid, pkt), RET 0xc (0x0040a0fd/0x0040a165). FindSlotByDPID
// ECX=transport+0x04 (0x00409efa; table view per Ghidra 0x00406310 THIS session:
// slots ptr [table+0x08]=t+0x0c, count [table+0x10]=t+0x14, stride 0x20
// dpid@+0x00, CS at [table+0x30]=t+0x34 with the static-init idiom);
// slot<0 -> XOR EAX RET 0 (0x00409f04 JL -> 0x0040a159). rec:
// dwPeerMask |= [slot*0x10+0x005422c0] (0x00409f14..2d); id/name(size+1 copy
// 0x00409f3a)/size+0x44/chunk WORD+0x48 (DIV guard: pinned >= 2)/cks WORD+0x4a ->
// +0x50/+0x58/+0x60; state=1 (0x00409f8a); VFS_Open(mgr, pkt->name, wb
// 0x5414cc, file, 0xcc) 0x00409f9a. NULL -> reply {id, status byte 0} via the
// WireOpcode(0x33) gate + wrapper (PUSH 5 / &rec+0) 0x00409fd0..fe -> RET 0.
// else INLINE append (0x00409ff4..0x0040a0b0: realloc 0x005231c0 / zero / memmove
// 0x00527ee0 / element copy / count++ - identical body to 0x00409c40 at index
// count, so the rebuilt impl call via -1 matches); transfers NULL -> 0x0040a104
// close path: VFS_CloseFile + CRT_remove(rec.name) 0x0040a11d + NACK reply -> 0;
// else reply (0x0040a0c7) and RET 1 in BOTH send arms (the state=2 store
// 0x0040a0dd hits only the dead stack copy).
RE_SELFTEST(0x00409ed0, "CNetFileTransferManager_OnReceiveFileHeader_32", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(
        uint32_t *, uint8_t *, const uint32_t *, const uint8_t *);
    st.ignore(0x0056f920, 0x400);        // CRT/SmartHeap (remove/realloc/iterator)
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    // player table at t+0x04 (Ghidra 0x00406310 THIS session: slots ptr =
    // [table+0x08] = t+0x0c, stride 0x20 dpid@+0x00; count = [table+0x10] = t+0x14;
    // CS = table+0x30 = t+0x34 via real kernel32 Enter/Leave, static-init idiom)
    for (int i = 0; i < 4; i++) *(uint32_t *)(t + 0x80 + i * 0x20) = 0x1000u + (uint32_t)i;
    *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)(t + 0x80);
    *(uint32_t *)(t + 0x14) = 4;
    memset(t + 0x34, 0, 0x18);
    ((CRITICAL_SECTION *)(t + 0x34))->LockCount = -1;   // static-init CS idiom
    *(uint32_t *)(t + 0x54) = st.range(0, 1) ? 0x1002u : st.range(1, 0x8000);
    uint32_t did = *(uint32_t *)(t + 0x54);
    int hit = (did >= 0x1000 && did <= 0x1003) ? (int)(did - 0x1000) : -1;
    *(uint32_t *)(uintptr_t)(0x005422c0 + (uint32_t)(hit >= 0 ? hit : 0) * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);
    uint8_t *carve = (uint8_t *)st.buf(1, 0x100);
    uint8_t *img = (uint8_t *)st.buf(2, 0x20);          // never read (no chunk loop here)
    netst_vfsArm(st, carve, img, 0x20, (int)(st.range(0, 3) != 0));   // 25% open fail
    uint32_t *self = (uint32_t *)st.buf(3, 0x18);
    CDynArray *arr = (st.range(0, 3) == 0) ? NULL : (CDynArray *)st.buf(4, sizeof(CDynArray));
    if (arr) {
        // 140z-V5b (session 544): the grow-path arm (nCount == nCapacity, reaching the
        // realloc 0x0040a00d / store-back 0x0040a036 / zero-tail 0x0040a04b blocks and
        // taking the row to 16/18) was TRIED and REVERTED: the grown buffer adds 120
        // recorded bytes, the total crosses the harness's 512-byte re-run threshold, and
        // the appended record stores the mock-stream pointer at record +0x48 (slot
        // E-0x30, store 00409fa1) - a st.buf ARENA address that moves between the two
        // identical runs (Q52 re-init). Zeroing that cell did not clear the flag in the
        // full-suite context (case 15 stayed NONDET), so the grow arms join Q138's class:
        // armed only when the recorded window can be made fully run-stable.
        arr->nCount = (int32_t)st.range(0, 1);
        arr->nElemSize = 0x78;
        arr->nCapacity = 2;
        arr->nGrowBy = 1;
        arr->bZeroInit = 1;
        arr->pData = crt_malloc(2 * 0x78);
        st.ret(arr->pData != 0);
        st.fill(arr->pData, 2 * 0x78);
        st.ret_bytes(arr->pData, 2 * 0x78);
    }
    self[0x10 / 4] = (uint32_t)(uintptr_t)arr;
    uint8_t *pkt = (uint8_t *)st.buf(5, 0x100);
    *(uint32_t *)(pkt + 0x00) = st.rand();
    netst_putname(st, (char *)(pkt + 0x04));            // <= 0x40 window, NUL-safe
    *(uint32_t *)(pkt + 0x44) = st.range(0, 0x800);     // size
    *(uint16_t *)(pkt + 0x48) = (uint16_t)st.range(2, 0x100);   // chunk != 0 (DIV guard)
    *(uint16_t *)(pkt + 0x4a) = (uint16_t)st.rand();    // checksum
    int32_t r = st.call<Fn>(self, t, (const uint32_t *)(t + 0x54), pkt);
    st.ret(r);
    if (arr) {
        st.ret((uint32_t)arr->nCount);
        st.ret((uint32_t)arr->nCapacity);
        st.ret_bytes(arr->pData, (size_t)arr->nCapacity * 0x78u);
        arr->pData = 0;
    }
}

// ---------------------------------------------------------------- M136z chunk 3 (session 564)
// The last 5 blind functions. The three transfer-manager functions use an st.buf
// record block (stride 0x78; the inline Remove-at only memmoves + zeroes, it
// never reallocs, so no heap block is needed), the mock VFS stream from
// netst_vfsArm (now incl. its +0x2c Write slot) and the two proven 0x00414650
// arms from netst_sendArm. NotifyWrite/NotifyRead (0x004de2c0/0x004de290 fastcall)
// walk the four .bss listener dwords, all zero in the self-test process
// (st_options.cpp:94-96 precedent), so they just return on both sides.

// 0x0040a170 CNetFileTransferManager_OnReceiveFileChunk_34: thiscall ECX=self +
// (transport E+0x4, pkt E+0x8), RET 8 (c2 0800 at 0x0040a382/0x0040a391).
// Inline id scan over transfers(+0x10): id is rec+0x04 (scan starts pData+4,
// 0x0040a19f ADD ECX,4 / 0x0040a1ab ADD ECX,0x78); miss -> OR EBP,-1 (0x0040a1b2)
// -> return 0 (0x0040a1b5 JL). rec = pData + idx*nElemSize (0x0040a1bd..d6).
// Seek: stream-vtbl+0x10 with ((WORD pkt+4)*nChunkSize+0x58, 0) (0x0040a1e2..f2).
// len = chunkIdx==last ? nSize+0x50 - last*nChunkSize : nChunkSize, last =
// WORD+0x5c - 1 (0x0040a1f9..0x0040a211). Running byte-sum of the payload at
// pkt+6, 16-bit wrap into +0x62 (0x0040a21d..29). Write: vtbl+0x2c pushes
// (1, len, data) -> thiscall stub(self, data, len, 1) RET 0xc (0x0040a22b..36);
// EAX = written -> fastcall NotifyWrite CALL 0x004de2c0 (0x0040a23f).
// ok = (written == 1) (SETZ 0x0040a246 - the original tests the ITEM count);
// INC WORD +0x5e (0x0040a24c); done = (WORD +0x5e == WORD +0x5c); early return 1
// when !done && ok (0x0040a265 JNZ 0x0040a379) - the ACK is sent only when
// done || !ok. status = ok && done && run(+0x62)==wck(+0x60) (0x0040a26b..84).
// ACK {id, status byte}: WireOpcode(0x35) gate (lazy CALL 0x00407520 armed 1/8)
// + DIRECT 0x00414650 (PUSH ESI = rec, its +0 IS dwPeerMask; wire byte, &stack
// reply, len 5, reliable 1, extra 0; 0x0040a2a4..b8). Reload rec under bounds
// from the FRESH self->transfers (0x0040a2bd..e3, NULL -> return 1); VFS_Close
// 0x004dbd80 when pFile != 0 (the original STOREs pFile into the caller's pkt
// arg slot E+0x8 and passes &slot, 0x0040a2f6..ff - an unobservable stack slot);
// CRT_remove(rec.name) when sent==0 && state(+0x4c) > 0 (0x0040a304..18;
// netst_putname names are never real files -> -1 both sides); inline Remove-at
// (memmove 0x00527ee0 shift + nCount-- + bZeroInit(+0x14) zero-last,
// 0x0040a31b..77). Returns 0 only for the find/rec-NULL arms, else 1.
RE_SELFTEST(0x0040a170, "CNetFileTransferManager_OnReceiveFileChunk_34", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint32_t *, uint8_t *, const uint8_t *);
    st.ignore(0x0056f920, 0x400);      // SmartHeap/CRT stats (lazy table malloc, remove)
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));   // wire buf(7) 0x40 covers +0x35
    uint8_t *carve = (uint8_t *)st.buf(1, 0x100);
    uint8_t *img = (uint8_t *)st.buf(2, 0x100);
    st.fill(img, 0x100);
    netst_vfsArm(st, carve, img, (int)st.range(0, 0x100), 1);
    *(uint32_t *)(carve + 0x14) = 0;  // openFiles list head = 0 -> clean VFS_Close walk

    uint32_t *self = (uint32_t *)st.buf(3, 0x18);
    st.fill(self, 0x18);
    CDynArray *arr = (CDynArray *)st.buf(4, sizeof(CDynArray));
    uint8_t *recs = (uint8_t *)st.buf(5, 3 * 0x78);
    st.fill(recs, 3 * 0x78);
    arr->pData = recs;
    arr->nCount = (int32_t)st.range(1, 3);
    arr->nElemSize = 0x78;
    arr->nCapacity = 3;
    arr->nGrowBy = 1;
    arr->bZeroInit = (int32_t)(st.rand() & 1);
    self[0x10 / 4] = (st.range(0, 3) != 0) ? (uint32_t)(uintptr_t)arr : 0u;  // 1/4 NULL

    uint32_t id = st.rand() | 1u;
    int hit = (int)st.range(0, (uint32_t)arr->nCount - 1u);
    uint8_t *r0 = recs + hit * 0x78;
    for (int i = 0; i < 3; i++)       // all records on the mock stream (recs stay st.buf)
        *(uint32_t *)(recs + i * 0x78 + 0x48) = (uint32_t)(uintptr_t)(carve + 0x38);
    netst_putname(st, (char *)(r0 + 0x08));                          // CRT_remove arm
    *(uint32_t *)(r0 + 0x00) = st.range(0, 1) ? 0u : (st.rand() | 1u);  // mask -> 1 / 0
    *(uint32_t *)(r0 + 0x04) = id;
    *(int32_t *)(r0 + 0x4c) = (int32_t)st.range(0, 5) - 1;           // state -1..3
    uint32_t chunk = st.range(1, 0x40);
    uint32_t nChunks = st.range(1, 3);
    uint32_t doneC = st.range(0, 1) ? nChunks - 1u : st.range(0, nChunks);
    int32_t last = (int32_t)nChunks - 1;
    int32_t tail = (int32_t)st.range(0, 0x10);                       // last-chunk len
    *(int32_t *)(r0 + 0x50) = last * (int32_t)chunk + tail;          // nSize >= 0
    *(uint32_t *)(r0 + 0x58) = chunk;                                // nChunkSize
    *(uint16_t *)(r0 + 0x5c) = (uint16_t)nChunks;
    *(uint16_t *)(r0 + 0x5e) = (uint16_t)doneC;                      // nChunksDone
    *(uint16_t *)(r0 + 0x60) = (uint16_t)st.rand();                  // wChecksum

    uint8_t *pkt = (uint8_t *)st.buf(6, 0x100);
    st.fill(pkt, 0x100);
    uint32_t chunkIdx = st.range(0, nChunks);                        // == last sometimes
    *(uint32_t *)(pkt + 0x00) = (st.range(0, 3) != 0) ? id : (id + 1u);  // 1/4 scan miss
    *(uint16_t *)(pkt + 0x04) = (uint16_t)chunkIdx;
    int len = (chunkIdx == (uint32_t)last) ? tail : (int)chunk;      // bytes summed
    unsigned sum = 0;
    for (int i = 0; i < len; i++) sum += pkt[6 + i];
    if (st.range(0, 1))     // prepare the status-1 arm: run + sum == wChecksum (16-bit)
        *(uint16_t *)(r0 + 0x62) = (uint16_t)(*(uint16_t *)(r0 + 0x60) - sum);
    st.ret(st.call<Fn>(self, t, pkt));
    st.ret((uint32_t)arr->nCount);
}

// MSVC __fastcall target for the record's +0x70 completion callback (asm
// 0x0040a458..70: ECX = ctx(+0x74), EDX = name(+0x08), PUSH status, PUSH slot,
// CALL EAX with NO caller-side ADD ESP -> the callee pops both (RET 8); the
// final call at 0x0040a4aa..b0 pushes (bAllOk [+0x6c], -1)). MinGW fastcall is
// ECX/EDX + stdcall cleanup - the seam proven by the 0x00408430 test's objdump.
// The stub records per call into the ctx st.buf: [0] = call count, [1+k*2] =
// slot, [2+k*2] = status for k < 3 (no static state: both sides start from the
// same zeroed buffer, so the two calls of one side cannot leak into the other).
static void __attribute__((fastcall)) netst_xferCb(void *ctx, const char *name,
                                                   int slot, int status)
{
    uint32_t *c = (uint32_t *)ctx;
    uint32_t k = c[0];
    if (k < 3) { c[1 + k * 2] = (uint32_t)slot; c[2 + k * 2] = (uint32_t)status; }
    c[0] = k + 1;
    (void)name;
}

// 0x0040a3a0 CNetFileTransferManager_OnReceiveFileComplete_35: thiscall ECX=self
// + (transport E+0x4, pFromDpid E+0x8, pkt E+0xc), RET 0xc (0x0040a567/a573).
// The "NOT self-testable (CRITICAL_SECTION, VFS teardown)" claim in
// net_opcodes.cpp is OBSOLETE: the Enter/LeaveCS at 0x0040a41f/45/4f go through
// IAT slots [0x0060058c]/[0x00600618] = REAL kernel32 on both sides, and the
// dpid scan here is INLINE (the asm is [EBX+0x14] count, [EBX+0x0c] pPlayers
// stride 0x20, dpid@+0 - the C++ implements exactly that, so the comment's
// FindSlotByDPID/0x00406310 framing costs nothing and no code changes).
// slot = i on match, -1 on miss (OR ESI,-1 at 0x0040a455, LeaveCS on BOTH
// paths). pCallback(+0x70) NULL vs netst_xferCb arms, ctx +0x74 = st.buf(7).
// bAllOk(+0x6c) = (old != 0 && pkt status byte@+4 != 0) (0x0040a472..8d);
// DEC nPendingDone(+0x68), JNZ -> return 1 early (0x0040a497: no final cb, no
// close, NO remove); on 0 the final cb (slot -1, status = +0x6c), then reload
// rec from the FRESH self->transfers with the saved idx (0x0040a4b2..de;
// NULL -> 1), VFS_Close 0x004dbd80 when pFile != 0 (original stores pFile into
// the caller's pkt arg slot E+0xc and passes &slot, 0x0040a4ef..f8 -
// unobservable), inline Remove-at (0x0040a4fd..559). NO CRT_remove here.
// Returns 0 for the id-miss / rec-NULL arms, else 1.
RE_SELFTEST(0x0040a3a0, "CNetFileTransferManager_OnReceiveFileComplete_35", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(
        uint32_t *, uint8_t *, const uint32_t *, const uint32_t *);
    st.ignore(0x0056f920, 0x400);      // SmartHeap/CRT stats (memmove bookkeeping)
    uint8_t *t = (uint8_t *)st.buf(0, 0x100);
    st.fill(t, 0x100);
    uint8_t *players = (uint8_t *)st.buf(1, 4 * 0x20);
    st.fill(players, 4 * 0x20);
    uint32_t *fromDpid = (uint32_t *)st.buf(2, 4);
    *fromDpid = st.rand();
    *(uint32_t *)(t + 0x0c) = (uint32_t)(uintptr_t)players;      // 0x0040a432
    *(int32_t *)(t + 0x14) = (int32_t)st.range(0, 4);            // 0x0040a425
    memset(t + 0x34, 0, 0x18);
    ((CRITICAL_SECTION *)(t + 0x34))->LockCount = -1;           // static-init CS idiom
    int32_t n = *(int32_t *)(t + 0x14);
    if (n > 0 && st.range(0, 1))                                // ~half dpid match
        *(uint32_t *)(players + st.range(0, (uint32_t)n - 1u) * 0x20) = *fromDpid;

    uint8_t *carve = (uint8_t *)st.buf(3, 0x100);   // VFS mgr: close arm only
    netst_vfsArm(st, carve, carve + 0xE0, 0x20, 1); // image never read here
    *(uint32_t *)(carve + 0x14) = 0;                // empty openFiles list walk

    uint32_t *self = (uint32_t *)st.buf(4, 0x18);
    st.fill(self, 0x18);
    CDynArray *arr = (CDynArray *)st.buf(5, sizeof(CDynArray));
    uint8_t *recs = (uint8_t *)st.buf(6, 3 * 0x78);
    st.fill(recs, 3 * 0x78);
    arr->pData = recs;
    arr->nCount = (int32_t)st.range(1, 3);
    arr->nElemSize = 0x78;
    arr->nCapacity = 3;
    arr->nGrowBy = 1;
    arr->bZeroInit = (int32_t)(st.rand() & 1);
    self[0x10 / 4] = (st.range(0, 3) != 0) ? (uint32_t)(uintptr_t)arr : 0u;  // 1/4 NULL
    uint32_t id = st.rand() | 1u;
    int hit = (int)st.range(0, (uint32_t)arr->nCount - 1u);
    uint8_t *r0 = recs + hit * 0x78;
    *(uint32_t *)(r0 + 0x04) = id;
    *(uint32_t *)(r0 + 0x48) = st.range(0, 1) ? (uint32_t)(uintptr_t)(carve + 0x38) : 0u;
    *(uint32_t *)(r0 + 0x70) = (st.range(0, 2) == 0) ? 0u
                                   : (uint32_t)(uintptr_t)&netst_xferCb;
    *(uint32_t *)(r0 + 0x74) = (uint32_t)(uintptr_t)st.buf(7, 0x20);  // ctx records
    *(int32_t *)(r0 + 0x68) = (int32_t)st.range(0, 4);   // nPendingDone DEC/JNZ arm
    // +0x6c bAllOk stays st.fill-random
    uint8_t *pkt = t + 0xC0;                            // {id, status byte at +4}
    *(uint32_t *)(pkt + 0x00) = (st.range(0, 3) != 0) ? id : (id + 1u);  // 1/4 miss
    *(uint32_t *)(pkt + 0x04) = st.rand();
    st.ret(st.call<Fn>(self, t, fromDpid, (const uint32_t *)pkt));
    st.ret((uint32_t)arr->nCount);
    st.ret(*(uint32_t *)(t + 0xC0));   // pkt buffer first dword (arg-slot clobber safe)
}

// 0x0040a580 CNetFileTransferManager_SendNextChunk_34: thiscall(self E-0x14 slot,
// transport E+0x4, rec E+0x8), RET 8 (0x0040a5e8/0x0040a64c) - ECX never read,
// so NULL is fine (chunk-1 recipe: pass the typed 0). SUB ESP,0x400 frame is the
// send payload (stack-local, not compared). The record comes straight in as
// arg2 - no transfers array. Header: [ESP+0x10]=rec->id, [ESP+0x14]=WORD
// nChunksDone(+0x5e) (0x0040a593..a2); last = WORD(+0x5c)-1, AND EAX,0xffff of
// the chunk index (0x0040a5a8); len = chunkIdx==last ? nSize+0x50 -
// last*nChunkSize : nChunkSize (0x0040a5b1..be). Read: vtbl+0x20 pushes
// (len, 1, frame+6) -> stub(frame+6, 1, len), RET 0xc (0x0040a5c4..d0); EAX=got
// -> fastcall NotifyRead 0x004de290 (0x0040a5d9, zero listeners); got == 0 ->
// return 0 (0x0040a5e0). WireOpcode(0x34) gate (lazy 1/8) then DIRECT 0x00414650
// (rec = &dwPeerMask+0, wire byte DL, frame, len+6, reliable 1, extra 0;
// 0x0040a5f1..0x0040a61e). sent != 0: INC WORD +0x5e, nBytesSent(+0x54) += len,
// and state(+0x4c) = -3 when total == nSize (0x0040a623..3c). Always return 1
// once got != 0. Observables: st.ret + the compared rec buffer (0x78 bytes) and
// the stream position in the carve buffer. pos > imageLen -> vRead returns a
// NEGATIVE leftover (clamped copy), which is != 0: the send still runs (the
// original only tests EBP != 0 at 0x0040a5de) - identical stub both sides.
RE_SELFTEST(0x0040a580, "CNetFileTransferManager_SendNextChunk_34", 120)
{
    typedef int32_t (__attribute__((thiscall)) *Fn)(uint32_t *, uint8_t *, uint8_t *);
    st.ignore(0x0056f920, 0x400);      // SmartHeap stats (lazy table malloc arm)
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));   // wire buf(7) covers +0x34
    uint8_t *carve = (uint8_t *)st.buf(1, 0x100);
    uint8_t *img = (uint8_t *)st.buf(2, 0x100);
    st.fill(img, 0x100);
    netst_vfsArm(st, carve, img, (int)st.range(0, 0x100), 1);
    Netst_Stream *s = (Netst_Stream *)(carve + 0x38);
    s->pos = (int32_t)st.range(0, 0x110);               // covers the got==0 arm
    uint8_t *rec = (uint8_t *)st.buf(3, 0x78);
    st.fill(rec, 0x78);
    *(uint32_t *)(rec + 0x00) = st.range(0, 1) ? 0u : (st.rand() | 1u);  // mask -> 1 / 0
    uint32_t chunk = st.range(1, 0x40);
    uint32_t nChunks = st.range(1, 4);
    int32_t last = (int32_t)nChunks - 1;
    int32_t tail = (int32_t)st.range(0, 0x10);
    *(int32_t *)(rec + 0x50) = last * (int32_t)chunk + tail;             // nSize
    *(uint32_t *)(rec + 0x54) = (uint32_t)st.range(0, 0x200);            // nBytesSent
    *(uint32_t *)(rec + 0x58) = chunk;
    *(uint16_t *)(rec + 0x5c) = (uint16_t)nChunks;
    *(uint16_t *)(rec + 0x5e) = (uint16_t)st.range(0, (uint32_t)nChunks); // done == last arm
    *(uint32_t *)(rec + 0x48) = (uint32_t)(uintptr_t)s;                  // pFile stream
    st.ret(st.call<Fn>((uint32_t *)0, t, rec));
}

// 0x0040aaa0 NetSend_BroadcastOpcode_43: fastcall ECX=transport, EDX=pkt, RET 0
// (0x0040aadd; the PUSH ECX at entry is popped by the POP ECX at the end, no
// stack args). Broadcast arms (pack asm): g_5745b8 by VALUE into the stack slot
// E-0x4 whose ADDRESS is the pPeerMask arg (0x0040aab5/aabc/aad2); wire byte
// [tbl+0x43] (0x0040aac9 - netst_sendArm's 0x40-byte buf(7) is TOO SMALL, so the
// table is re-pinned to a 0x48-byte slot 6: deterministic zero byte both sides);
// fixed len 0x10 (0x0040aac7), reliable 1 (0x0040aac5), extra 0 (0x0040aaba),
// lazy NetOpcodeTable_Initialize gate armed 1/8 like every sender here.
// EAX passthrough of 0x00414650 (mask 0 -> 1; mask != 0 + pool NULL -> 0) is the
// only observable - the pkt buffer is read-only, and g_5745b8 itself is only
// COPIED to the slot.
RE_SELFTEST(0x0040aaa0, "NetSend_BroadcastOpcode_43", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(void *, const uint8_t *);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(6, 0x48);   // covers +0x43 AND +0x44
    uint8_t *pkt = (uint8_t *)st.buf(1, 0x20);
    st.fill(pkt, 0x20);
    g_5745b8 = st.range(0, 1) ? 0u : (st.rand() | 1u);
    st.ret(st.call<Fn>(t, pkt));
}

// 0x0040aae0 NetSend_PeerOpcode_44: fastcall ECX=transport, EDX=pNetId + TWO
// stack args (data12 E+0x4, uExtra E+0x8), RET 8 (0x0040ab53) - the same
// MinGW-fastcall seam as the 0x004089c0 test (RET 8 == 2 stack args). netId =
// *pNetId (0x0040aae3); peerMask = the dword at 0x005422c4 + idx*0x10 where
// idx = netId >> (transport[+0x50] & 0x1f) (0x0040aaee SHR, 0x0040aaf3 SHL 4 =
// stride 0x10, 0x0040aaf6 read): that is the +0x04 of the slot the 0x00408740
// tests use at its +0x00 - write 0x005422c4 + idx*0x10 itself (idx kept 0..18,
// last touched dword 0x005423d4, below kNetPeerPriMask_5423f8's own table view).
// Payload {netId, data12[0], data12[1], data12[2], uExtra} (0x0040aaea..23, the
// interleave is store-order only) and the mask live in the SUB ESP,0x18 frame
// (not compared); wire byte [tbl+0x44] (0x0040ab3c, slot-6 table above), len
// 0x14, reliable 1, extra 0 (0x0040ab34..41). EAX passthrough again.
RE_SELFTEST(0x0040aae0, "NetSend_PeerOpcode_44", 250)
{
    typedef int (__attribute__((fastcall)) *Fn)(
        void *, const uint32_t *, const uint32_t *, uint32_t);
    uint8_t *t = (uint8_t *)st.buf(0, 0x400);
    netst_sendArm(st, t, (int)(st.range(0, 7) == 0));
    g_abyWireOpcodeTable_573d3c = (uint8_t *)st.buf(6, 0x48);   // [tbl+0x44]
    // M145-33 (review t3_s0747): same fix as the 0x00408740 test - shift to 28
    // (wrap class armable) and pin 0x005422c4 + (netId >> shift)*0x10, the dword
    // the 0x0040aaee SHR / 0x0040aaf3 SHL 4 / 0x0040aaf6 read chain actually
    // loads. Wrapped owner <= 15 -> last dword 0x005423f4? NO: 0x005422c4 +
    // 18*0x10 = 0x005423d4 (+4..7), below kNetPeerPriMask_5423f8 - unchanged.
    uint32_t shift = st.range(0, 28);
    *(uint32_t *)(t + 0x50) = shift;
    uint32_t idx = st.range(0, 18);
    uint32_t lo = shift ? (st.rand() & ((1u << shift) - 1u)) : 0u;
    uint32_t *netId = (uint32_t *)st.buf(1, 4);
    *netId = (idx << shift) | lo;
    uint32_t owner = *netId >> shift;                 // what 0x0040aaee-5422c4 chain reads
    *(uint32_t *)(uintptr_t)(0x005422c4 + owner * 0x10) =
        st.range(0, 1) ? 0u : (st.rand() | 1u);      // mask -> send 1 / 0
    uint32_t *data12 = (uint32_t *)st.buf(2, 0x10);
    st.fill(data12, 0x10);
    st.ret(st.call<Fn>(t, netId, data12, st.rand()));
}
